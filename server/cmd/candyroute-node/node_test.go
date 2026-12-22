// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"bytes"
	"crypto/ed25519"
	"crypto/rand"
	"crypto/tls"
	"encoding/base64"
	"encoding/json"
	"fmt"
	"io"
	"log"
	"net/http"
	"net/http/httptest"
	"net/netip"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"

	"github.com/gliterykitten/candyroute/server/proto"
)

type fake struct {
	peers map[string]netip.Addr
	rx    map[string]uint64
}

func (f *fake) add(k string, a netip.Addr) error     { f.peers[k] = a; return nil }
func (f *fake) remove(k string) error                { delete(f.peers, k); return nil }
func (f *fake) received() (map[string]uint64, error) { return f.rx, nil }

type rig struct {
	*Node
	wg   *fake
	key  ed25519.PrivateKey
	time time.Time
}

func setup(t *testing.T, change func(*Config)) *rig {
	pub, key, _ := ed25519.GenerateKey(nil)
	c := &Config{ID: "de-1", API: 443, Port: 51820, WAN: "eth0", Subnet: "10.87.0.0/24", Access: "pass", AccessKey: base64.StdEncoding.EncodeToString(pub), Capacity: 200, SSHPorts: []int{22}, MTU: 1420, dir: t.TempDir()}
	if change != nil {
		change(c)
	}
	if err := c.check(); err != nil {
		t.Fatal(err)
	}
	r := &rig{wg: &fake{map[string]netip.Addr{}, map[string]uint64{}}, key: key, time: time.Now()}
	r.Node = newNode(c, r.wg, func() time.Time { return r.time })
	return r
}

func device1() string {
	b := make([]byte, 32)
	_, _ = rand.Read(b)
	return base64.StdEncoding.EncodeToString(b)
}

func (r *rig) pass(key, id string, d time.Duration) string {
	return proto.SignPass(proto.Pass{ID: id, Key: key, Expires: r.time.Add(d).Unix()}, r.key)
}

func (r *rig) ask(from, method, path string, body any) (int, string) {
	raw, ok := body.([]byte)
	if !ok {
		raw, _ = json.Marshal(body)
	}
	q := httptest.NewRequest(method, path, bytes.NewReader(raw))
	q.RemoteAddr = from + ":4000"
	w := httptest.NewRecorder()
	r.ServeHTTP(w, q)
	return w.Code, w.Body.String()
}

func TestOnlyGoodPassesGetIn(t *testing.T) {
	r := setup(t, nil)
	k := device1()
	_, stranger, _ := ed25519.GenerateKey(nil)
	for i, c := range []struct {
		name string
		q    proto.SessionRequest
		code int
	}{
		{"no pass", proto.SessionRequest{Key: k}, 403},
		{"another device's pass", proto.SessionRequest{Key: device1(), Pass: r.pass(k, "a", time.Hour)}, 403},
		{"an expired pass", proto.SessionRequest{Key: k, Pass: r.pass(k, "a", -time.Hour)}, 403},
		{"a forged pass", proto.SessionRequest{Key: k, Pass: proto.SignPass(proto.Pass{ID: "a", Key: k, Expires: 1 << 40}, stranger)}, 403},
		{"no key", proto.SessionRequest{Pass: r.pass("", "a", time.Hour)}, 400},
		{"a key with an option in it", proto.SessionRequest{Key: "remove --x"}, 400},
		{"a good pass", proto.SessionRequest{Key: k, Pass: r.pass(k, "a", time.Hour)}, 200},
	} {
		if code, body := r.ask(fmt.Sprintf("198.51.100.%d", i+1), "POST", "/v1/session", c.q); code != c.code {
			t.Errorf("%s: %d %s", c.name, code, body)
		}
	}
	if len(r.wg.peers) != 1 {
		t.Errorf("%d devices in the tunnel, not 1", len(r.wg.peers))
	}
}

func TestPassTakenBackOrEnded(t *testing.T) {
	r := setup(t, nil)
	a, b := device1(), device1()
	r.ask("1.1.1.1", "POST", "/v1/session", proto.SessionRequest{Key: a, Pass: r.pass(a, "gone", time.Hour)})
	r.ask("1.1.1.1", "POST", "/v1/session", proto.SessionRequest{Key: b, Pass: r.pass(b, "short", 40*time.Second)})
	if err := os.WriteFile(filepath.Join(r.c.dir, "revoked"), []byte("gone\n"), 0o644); err != nil {
		t.Fatal(err)
	}
	r.sweep()
	if _, in := r.wg.peers[a]; in || len(r.wg.peers) != 1 {
		t.Error("a revoked device stayed")
	}
	if code, _ := r.ask("1.1.1.1", "POST", "/v1/session", proto.SessionRequest{Key: a, Pass: r.pass(a, "gone", time.Hour)}); code != 403 {
		t.Error("a revoked pass got in again")
	}
	r.time = r.time.Add(41 * time.Second)
	r.sweep()
	if len(r.wg.peers) != 0 {
		t.Error("a device stayed after its pass ended")
	}
}

func TestForgetsQuietDevices(t *testing.T) {
	r := setup(t, func(c *Config) { c.Access = "open" })
	a, b := device1(), device1()
	first, no := r.admit(proto.SessionRequest{Key: a})
	if no != nil {
		t.Fatal(no)
	}
	_, _ = r.admit(proto.SessionRequest{Key: b})
	for i := range 10 {
		r.time = r.time.Add(15 * time.Second)
		r.wg.rx[a] = uint64(i + 1)
		r.sweep()
	}
	if _, in := r.wg.peers[a]; !in {
		t.Error("a device in use was forgotten")
	}
	if len(r.devices) != 1 || len(r.wg.peers) != 1 || len(r.taken) != 1 || len(r.tries) != 0 {
		t.Error("something about the quiet device was kept")
	}
	again := setup(t, func(c *Config) { c.Access = "open" })
	if second, _ := again.admit(proto.SessionRequest{Key: a}); second.Address != first.Address {
		t.Error("the address changed after a restart")
	}
}

func TestLimits(t *testing.T) {
	r := setup(t, func(c *Config) { c.Access = "open"; c.Subnet = "10.87.0.0/28"; c.Capacity = 13 })
	seen := map[string]bool{}
	for i := range 13 {
		a, no := r.admit(proto.SessionRequest{Key: device1()})
		if no != nil || seen[a.Address] || a.Address == "10.87.0.0" || a.Address == "10.87.0.1" || a.Address == "10.87.0.15" {
			t.Fatal(i, a, no)
		}
		seen[a.Address] = true
	}
	if _, no := r.admit(proto.SessionRequest{Key: device1()}); no == nil || no.code != 503 {
		t.Error("a full server let someone in")
	}
	if _, body := r.ask("9.9.9.9", "GET", "/v1/health", nil); !strings.Contains(body, `"load":100,"accepting":false`) {
		t.Error("health: " + body)
	}
	limited := 0
	for range 30 {
		if code, _ := r.ask("203.0.113.9", "POST", "/v1/session", proto.SessionRequest{Key: "x"}); code == 429 {
			limited++
		}
	}
	if limited != 18 {
		t.Errorf("%d of 30 were rate limited", limited)
	}
	if code, _ := r.ask("203.0.113.10", "GET", "/v1/health", nil); code != 200 {
		t.Error("one sender's limit hit another")
	}
	for i := range 80 { // one IPv6 household can't be many
		if code, _ := r.ask(fmt.Sprintf("[2001:db8::%x]", i+1), "GET", "/v1/health", nil); i >= 60 && code != 429 {
			t.Fatal("an IPv6 network got around the limit")
		}
	}
}

func TestBadRequests(t *testing.T) {
	r := setup(t, nil)
	for i, c := range []struct {
		method, path string
		body         any
		code         int
	}{
		{"GET", "/", nil, 404}, {"GET", "/v1/session", nil, 404}, {"DELETE", "/v1/session", nil, 404}, {"POST", "/v1/health", nil, 404}, {"GET", "/../etc/candyroute-node/wg.key", nil, 404},
		{"POST", "/v1/session", []byte("{"), 400}, {"POST", "/v1/session", bytes.Repeat([]byte("a"), 5000), 400}, {"POST", "/v1/session", []byte(`{"key":5}`), 400},
	} {
		if code, _ := r.ask(fmt.Sprintf("198.51.100.%d", i+1), c.method, c.path, c.body); code != c.code {
			t.Errorf("%s %s: %d", c.method, c.path, code)
		}
	}
}

func TestNothingPersonalIsKept(t *testing.T) {
	r := setup(t, nil)
	var logged bytes.Buffer
	log.SetOutput(&logged)
	defer log.SetOutput(os.Stderr)
	k := device1()
	r.ask("203.0.113.77", "POST", "/v1/session", proto.SessionRequest{Key: k, Pass: r.pass(k, "passid", time.Hour)})
	r.ask("203.0.113.77", "POST", "/v1/session", proto.SessionRequest{Key: device1(), Pass: "crp1.x.y"})
	r.sweep()
	raw, _ := json.Marshal(r.status())
	_, health := r.ask("203.0.113.78", "GET", "/v1/health", nil)
	all := string(raw) + health + logged.String()
	for _, s := range []string{"203.0.113", k, "passid", r.wg.peers[k].String()} {
		if strings.Contains(all, s) {
			t.Errorf("%q shows in the status, health or log: %s", s, all)
		}
	}
	files, _ := os.ReadDir(r.c.dir)
	if len(files) != 0 {
		t.Error("something was written to disk")
	}
}

func TestTLS(t *testing.T) {
	r := setup(t, nil)
	if err := os.WriteFile(filepath.Join(r.c.dir, "wg.key"), nil, 0o600); err != nil {
		t.Fatal(err)
	}
	if err := makeKeys(r.c); err != nil {
		t.Fatal(err)
	}
	cert, err := tls.LoadX509KeyPair(filepath.Join(r.c.dir, "tls.crt"), filepath.Join(r.c.dir, "tls.key"))
	if err != nil {
		t.Fatal(err)
	}
	s := httptest.NewUnstartedServer(r)
	s.TLS = tlsConfig(cert)
	s.Config.ErrorLog = log.New(io.Discard, "", 0)
	s.StartTLS()
	defer s.Close()
	at := strings.TrimPrefix(s.URL, "https://")
	// only the handshake's version matters here; the certificate is checked by the app's own tests
	if c, err := tls.Dial("tcp", at, &tls.Config{MaxVersion: tls.VersionTLS12, InsecureSkipVerify: true}); err == nil {
		_ = c.Close()
		t.Error("TLS 1.2 was accepted")
	}
	if _, err := http.Get(s.URL); err == nil {
		t.Error("a client that trusts only public authorities accepted the certificate")
	}
	if st, _ := os.Stat(filepath.Join(r.c.dir, "tls.key")); st.Mode().Perm() != 0o600 {
		t.Error("tls.key can be read by others")
	}
}

func TestConfig(t *testing.T) {
	dir := t.TempDir()
	for name, text := range map[string]string{
		"no access key": `{"id":"a","wan":"eth0"}`, "shell in wan": `{"id":"a","wan":"eth0; id","access":"open"}`, "rules in wan": `{"id":"a","wan":"e\" accept","access":"open"}`,
		"public subnet": `{"id":"a","wan":"eth0","access":"open","subnet":"8.8.8.0/24"}`, "unknown": `{"id":"a","wan":"eth0","access":"open","acces":"x"}`,
		"huge capacity": `{"id":"a","wan":"eth0","access":"open","subnet":"10.0.0.0/28","capacity":99}`, "ssh": `{"id":"a","wan":"eth0","access":"open","sshFrom":["x"]}`, "id": `{"id":"../a","wan":"eth0","access":"open"}`,
	} {
		_ = os.WriteFile(filepath.Join(dir, "config.json"), []byte(text), 0o600)
		if _, err := load(dir); err == nil {
			t.Error(name, "was accepted")
		}
	}
	_ = os.WriteFile(filepath.Join(dir, "config.json"), []byte(`{"id":"a","wan":"eth0","access":"open"}`), 0o600)
	if c, err := load(dir); err != nil || c.gateway().String() != "10.87.0.1" {
		t.Error("a good config was refused", err)
	}
}

func FuzzAPI(f *testing.F) {
	f.Add([]byte(`{"key":"a","pass":"crp1.a.b"}`))
	pub, _, _ := ed25519.GenerateKey(nil)
	c := &Config{ID: "x", API: 1, Port: 1, WAN: "e", Subnet: "10.0.0.0/24", Access: "pass", AccessKey: base64.StdEncoding.EncodeToString(pub), Capacity: 9, MTU: 1420}
	if err := c.check(); err != nil {
		f.Fatal(err)
	}
	f.Fuzz(func(t *testing.T, b []byte) {
		n := newNode(c, &fake{map[string]netip.Addr{}, nil}, time.Now)
		q := httptest.NewRequest("POST", "/v1/session", bytes.NewReader(b))
		w := httptest.NewRecorder()
		n.ServeHTTP(w, q)
		if w.Code == 200 {
			t.Errorf("admitted by %q", b)
		}
	})
}
