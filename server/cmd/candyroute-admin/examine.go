// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"bytes"
	"crypto/ed25519"
	"crypto/rand"
	"crypto/tls"
	"crypto/x509"
	"encoding/base64"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"net"
	"net/http"
	"os"
	"os/exec"
	"regexp"
	"strings"
	"sync"
	"time"

	"github.com/gliterykitten/candyroute/server/proto"
)

// client trusts one certificate only: the one that came over SSH.
func client(k *Known) (*http.Client, *tls.Config, error) {
	der, err := base64.StdEncoding.DecodeString(k.Cert)
	if err != nil {
		return nil, nil, err
	}
	cert, err := x509.ParseCertificate(der)
	if err != nil {
		return nil, nil, err
	}
	pool := x509.NewCertPool()
	pool.AddCert(cert)
	t := &tls.Config{RootCAs: pool, ServerName: proto.CertName(k.ID), MinVersion: tls.VersionTLS13}
	return &http.Client{Timeout: 8 * time.Second, Transport: &http.Transport{TLSClientConfig: t, DisableKeepAlives: true}}, t, nil
}

func at(k *Known, path string) string { return fmt.Sprintf("https://%s:%d%s", k.Host, k.API, path) }

func health(k *Known) (h proto.Health, err error) {
	c, _, err := client(k)
	if err != nil {
		return h, err
	}
	r, err := c.Get(at(k, "/v1/health"))
	if err != nil {
		return h, err
	}
	defer r.Body.Close()
	if err = json.NewDecoder(io.LimitReader(r.Body, 4096)).Decode(&h); err == nil && (r.StatusCode != 200 || h.ID != k.ID) {
		err = errors.New("another server answered")
	}
	return h, err
}

func session(k *Known, q proto.SessionRequest) (int, error) {
	c, _, err := client(k)
	if err != nil {
		return 0, err
	}
	raw, _ := json.Marshal(q)
	r, err := c.Post(at(k, "/v1/session"), "application/json", bytes.NewReader(raw))
	if err != nil {
		return 0, err
	}
	_ = r.Body.Close()
	return r.StatusCode, nil
}

// openPorts tries every low port and the usual high ones.
func openPorts(host string) []int {
	ports := []int{1433, 1521, 2049, 2375, 2376, 2379, 3000, 3306, 3389, 4444, 5000, 5355, 5432, 5601, 5900, 5984, 6379, 6443, 8000, 8008, 8080, 8081, 8086, 8443, 8888, 9000, 9090, 9100, 9200, 10250, 11211, 27017}
	for p := 1; p <= 1024; p++ {
		ports = append(ports, p)
	}
	var mu sync.Mutex
	var open []int
	var wait sync.WaitGroup
	slot := make(chan struct{}, 200)
	for _, p := range ports {
		wait.Add(1)
		slot <- struct{}{}
		go func() {
			defer wait.Done()
			defer func() { <-slot }()
			if c, err := net.DialTimeout("tcp", net.JoinHostPort(host, fmt.Sprint(p)), 2*time.Second); err == nil {
				_ = c.Close()
				mu.Lock()
				open = append(open, p)
				mu.Unlock()
			}
		}()
	}
	wait.Wait()
	return open
}

type item struct {
	Name string `json:"name"`
	OK   bool   `json:"ok"`
	Note string `json:"note"`
}

// examine runs every test on one server and notes the result.
func examine(s *State, k *Known) string {
	var out []item
	add := func(name string, ok bool, note string) { out = append(out, item{name, ok, note}) }

	_, err := health(k)
	add("answers over TLS 1.3 with its own certificate", err == nil, fmt.Sprint(err))
	_, t, err := client(k)
	if err == nil {
		old := t.Clone()
		old.MinVersion, old.MaxVersion = 0, tls.VersionTLS12
		c, e := tls.DialWithDialer(&net.Dialer{Timeout: 5 * time.Second}, "tcp", net.JoinHostPort(k.Host, fmt.Sprint(k.API)), old)
		if e == nil {
			_ = c.Close()
		}
		var netErr net.Error
		add("refuses older TLS", e != nil && !(errors.As(e, &netErr) && netErr.Timeout()), "it accepted TLS 1.2, or didn't answer")
	}
	if s.Access == "pass" {
		b := make([]byte, 32)
		_, _ = rand.Read(b)
		key := base64.StdEncoding.EncodeToString(b)
		code, e := session(k, proto.SessionRequest{Key: key})
		add("refuses a device without a pass", e == nil && code == 403, fmt.Sprint(code, e))
		_, stranger, _ := ed25519.GenerateKey(nil)
		code, e = session(k, proto.SessionRequest{Key: key, Pass: proto.SignPass(proto.Pass{ID: "x", Key: key, Expires: time.Now().Add(time.Hour).Unix()}, stranger)})
		add("refuses a forged pass", e == nil && code == 403, fmt.Sprint(code, e))
	}

	// from the inside, all over one SSH connection
	text, err := ssh(k, "candyroute-node audit; candyroute-node selftest; candyroute-node where; cat /etc/candyroute-node/config.json; candyroute-node identity", nil)
	d := json.NewDecoder(strings.NewReader(text))
	var a, b []item
	var ms map[string]float64
	var conf struct {
		SSHPorts  []int  `json:"sshPorts"`
		Access    string `json:"access"`
		AccessKey string `json:"accessKey"`
	}
	var who proto.Server
	if e := errors.Join(d.Decode(&a), d.Decode(&b), d.Decode(&ms), d.Decode(&conf), d.Decode(&who)); err != nil || e != nil {
		add("can be examined over SSH", false, fmt.Sprint(errors.Join(err, e)))
	} else {
		out = append(append(out, a...), b...)
		add("has the identity it was set up with", who.Key == k.Key && who.Cert == k.Cert, "its keys changed; set it up again")
		add("admits devices the way it was told to", conf.Access == s.Access && (s.Access == "open" || conf.AccessKey == base64.StdEncoding.EncodeToString(s.PassPub)), "its access settings changed")
		evidence, problem := locate(place{k.City, k.Lat, k.Lon}, ms)
		k.Evidence = evidence
		add("its answer times fit "+k.City, problem == "", problem)
	}
	allowed := map[int]bool{k.API: true}
	for _, p := range conf.SSHPorts {
		allowed[p] = true
	}
	var extra []string
	for _, p := range openPorts(k.Host) {
		if !allowed[p] {
			extra = append(extra, fmt.Sprint(p))
		}
	}
	add("no other port is open to the internet", len(extra) == 0, "open: "+strings.Join(extra, ", "))
	args := []string{"-v", "-o", "PreferredAuthentications=none", "-o", "BatchMode=yes", "-o", "ConnectTimeout=10"}
	if f := os.Getenv("CANDYROUTE_ADMIN_SSH_CONFIG"); f != "" {
		args = append([]string{"-F", f}, args...)
	}
	said, _ := exec.Command("ssh", append(args, k.SSH, "true")...).CombinedOutput()
	m := regexp.MustCompile(`Authentications that can continue: (\S+)`).FindSubmatch(said)
	add("SSH offers only key logins", m != nil && string(m[1]) == "publickey", "it offers more, or didn't answer")

	var w strings.Builder
	fmt.Fprintf(&w, "%s (%s, %s)\n", k.ID, k.City, k.Provider)
	k.Passed, k.Failed, k.When, k.Checked = true, nil, time.Now().UTC().Truncate(time.Second), time.Now().UTC().Format("2006-01-02")
	for _, i := range out {
		if i.OK {
			fmt.Fprintln(&w, "  ok    "+i.Name)
			continue
		}
		k.Passed = false
		k.Failed = append(k.Failed, i.Note)
		fmt.Fprintln(&w, "  FAIL  "+i.Name+": "+i.Note)
	}
	return w.String()
}
