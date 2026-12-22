// SPDX-License-Identifier: GPL-3.0-or-later

// candyroute-admin is for whoever runs CandyRoute's servers. It sets servers
// up over SSH, tests them, and signs the list that the app trusts. A server
// that fails one test can't get into the list.
package main

import (
	"archive/tar"
	"bytes"
	"crypto/ed25519"
	"crypto/rand"
	"embed"
	"encoding/base64"
	"encoding/hex"
	"encoding/json"
	"errors"
	"flag"
	"fmt"
	"net/netip"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"slices"
	"strings"
	"sync"
	"time"

	"github.com/gliterykitten/candyroute/server/proto"
)

//go:embed deploy
var deploy embed.FS

const usage = `candyroute-admin: run CandyRoute's servers

  init [--open] [--app DIR]     make the signing keys (once); DIR is CandyRoute's source,
                                which then trusts lists signed with them
  add ID --country DE --provider NAME --ssh root@ADDRESS
                                set a server up and test it. Other countries: also
                                --name, --city, --at LAT,LON. More: --ssh-from, --capacity
  check [ID...]                 test servers again, from outside and inside
  publish [--out FILE] [--days 30] [--contact TEXT]
                                test every server, then sign the list of those that passed
  list                          the countries, the servers and their last test
  pass DEVICE-KEY [--days 90]   let one device in
  revoke PASS-ID...             take passes back, on every server
  watch                         look at every server once a minute
  remove ID [--wipe]            take a server off the list; --wipe also cleans it

Keys and notes are in ~/.config/candyroute-admin. Back up keys.json: without it
nobody can ever sign a list again that existing apps accept.
`

// Known is what this computer remembers about a server.
type Known struct {
	proto.Server
	SSH    string    `json:"ssh"`
	Lat    float64   `json:"lat"`
	Lon    float64   `json:"lon"`
	Passed bool      `json:"passed"`
	When   time.Time `json:"when"`
	Failed []string  `json:"failed,omitempty"`
}

type State struct {
	Access  string   `json:"access"`
	ListPub []byte   `json:"listPub"`
	PassPub []byte   `json:"passPub"`
	Serial  int64    `json:"serial"`
	Contact string   `json:"contact"`
	Revoked []string `json:"revoked"`
	Servers []*Known `json:"servers"`
}

var dir = func() string {
	if d := os.Getenv("CANDYROUTE_ADMIN_DIR"); d != "" {
		return d
	}
	d, _ := os.UserConfigDir()
	return filepath.Join(d, "candyroute-admin")
}()

func (s *State) save() error { return writeJSON(filepath.Join(dir, "servers.json"), s) }
func (s *State) find(id string) *Known {
	for _, k := range s.Servers {
		if k.ID == id {
			return k
		}
	}
	return nil
}

var sshRule = regexp.MustCompile(`^([a-z_][a-z0-9_-]*@)?[0-9A-Za-z.:-]+$`)

// ssh runs a script on a server. Its host key is checked by ssh itself, the
// first time by you.
func ssh(k *Known, script string, input []byte) (string, error) {
	args := []string{"-o", "ConnectTimeout=10", "-o", "ServerAliveInterval=15"}
	if f := os.Getenv("CANDYROUTE_ADMIN_SSH_CONFIG"); f != "" {
		args = append(args, "-F", f)
	}
	if !strings.HasPrefix(k.SSH, "root@") {
		script = "sudo -n bash -c '" + strings.ReplaceAll(script, "'", `'\''`) + "'"
	}
	c := exec.Command("ssh", append(args, k.SSH, script)...)
	c.Stdin = bytes.NewReader(input)
	c.Stderr = os.Stderr
	out, err := c.Output()
	return string(out), err
}

func initKeys(open bool, app string) error {
	var s State
	keys := filepath.Join(dir, "keys.json")
	if _, err := os.Stat(keys); err == nil {
		if err := readJSON(filepath.Join(dir, "servers.json"), &s); err != nil {
			return err
		}
		fmt.Println("The keys exist already, so they stay as they are.")
	} else {
		one := passphrase("New passphrase for the signing keys")
		if len(one) < 10 {
			return errors.New("the passphrase needs at least 10 characters")
		}
		if passphrase("Once more") != one {
			return errors.New("that wasn't the same")
		}
		k := Keys{make([]byte, 32), make([]byte, 32)}
		_, _ = rand.Read(k.List)
		_, _ = rand.Read(k.Pass)
		s = State{Access: "pass", ListPub: k.list().Public().(ed25519.PublicKey), PassPub: k.pass().Public().(ed25519.PublicKey)}
		if open {
			s.Access = "open"
		}
		if err := saveKeys(keys, k, one); err != nil {
			return err
		}
		if err := s.save(); err != nil {
			return err
		}
		fmt.Println("Made the signing keys in " + dir + ". Back up keys.json somewhere safe.")
	}
	pub := base64.StdEncoding.EncodeToString(s.ListPub)
	if app == "" {
		fmt.Println("The app must know this key (data/network.json, \"key\"): " + pub)
		return nil
	}
	file := filepath.Join(app, "data", "network.json")
	var n map[string]any
	if err := readJSON(file, &n); err != nil {
		return err
	}
	n["key"] = pub
	raw, _ := json.MarshalIndent(n, "", " ")
	if err := os.WriteFile(file, append(raw, '\n'), 0o644); err != nil {
		return err
	}
	fmt.Println("CandyRoute now trusts lists signed with your key. Build it again and commit " + file + ".")
	return nil
}

func add(s *State, id string, a []string) error {
	f := flag.NewFlagSet("add", flag.ContinueOnError)
	country, name, city := f.String("country", "", ""), f.String("name", "", ""), f.String("city", "", "")
	at, provider, to := f.String("at", "", ""), f.String("provider", "", ""), f.String("ssh", "", "")
	host, from, capacity := f.String("host", "", ""), f.String("ssh-from", "", ""), f.Int("capacity", 200, "")
	api, port := f.Int("api", 443, ""), f.Int("port", 51820, "")
	if err := f.Parse(a); err != nil {
		return err
	}
	if !regexp.MustCompile(`^[a-z0-9]([a-z0-9-]{0,30}[a-z0-9])?$`).MatchString(id) {
		return errors.New("the id needs small letters, digits and dashes, such as de-fra-1")
	}
	if !sshRule.MatchString(*to) || *provider == "" || !regexp.MustCompile(`^[A-Z]{2}$`).MatchString(*country) {
		return errors.New("--country (two capitals), --provider and --ssh are needed")
	}
	k := &Known{SSH: *to}
	k.ID, k.Country, k.Name, k.City, k.Provider, k.API, k.Port = id, *country, *name, *city, *provider, *api, *port
	for _, l := range launch {
		if l.code == *country && (*city == "" || *city == l.city.name) {
			k.Name, k.City, k.Lat, k.Lon = l.name, l.city.name, l.city.lat, l.city.lon
		}
	}
	if *at != "" {
		if _, err := fmt.Sscanf(*at, "%f,%f", &k.Lat, &k.Lon); err != nil {
			return errors.New("--at needs latitude,longitude, such as 50.08,14.44")
		}
	}
	if k.Name == "" || k.City == "" || (k.Lat == 0 && k.Lon == 0) {
		return errors.New("this place isn't known yet: also give --name, --city and --at")
	}
	k.Host = *host
	if k.Host == "" {
		k.Host = (*to)[strings.Index(*to, "@")+1:]
	}
	ip, err := netip.ParseAddr(k.Host)
	if err != nil || !ip.Is4() {
		return errors.New("--host needs the server's IPv4 address")
	}
	conf := map[string]any{"id": id, "api": *api, "port": *port, "wan": "@WAN@", "access": s.Access, "accessKey": base64.StdEncoding.EncodeToString(s.PassPub), "capacity": *capacity, "sshPorts": []string{"@SSH@"}}
	if *from != "" {
		conf["sshFrom"] = strings.Split(*from, ",")
	}
	bundle, err := pack(conf)
	if err != nil {
		return err
	}
	fmt.Println("Setting up " + id + ". This takes a few minutes.")
	out, err := ssh(k, `set -e; d=$(mktemp -d); trap "rm -rf $d" EXIT; tar -x -C $d; bash $d/setup-node.sh`, bundle)
	if err != nil {
		return fmt.Errorf("the setup failed: %w", err)
	}
	_, text, ok := strings.Cut(out, "IDENTITY ")
	if !ok || json.Unmarshal([]byte(text), &k.Server) != nil || k.ID != id || !proto.ValidKey(k.Key) {
		return errors.New("the server's answer makes no sense")
	}
	// a second connection proves that the new SSH settings and firewall let us in
	if _, err := ssh(k, "candyroute-setup --keep", nil); err != nil {
		return errors.New("no way back in after the setup. The server takes its firewall and SSH settings back within three minutes")
	}
	if i := slices.IndexFunc(s.Servers, func(o *Known) bool { return o.ID == id }); i >= 0 {
		s.Servers[i] = k
	} else {
		s.Servers = append(s.Servers, k)
	}
	if err := s.save(); err != nil {
		return err
	}
	return check(s, []string{id})
}

// pack is everything the server needs, as one tar file.
func pack(conf map[string]any) ([]byte, error) {
	var b bytes.Buffer
	t := tar.NewWriter(&b)
	put := func(name string, data []byte) {
		_ = t.WriteHeader(&tar.Header{Name: name, Mode: 0o700, Size: int64(len(data))})
		_, _ = t.Write(data)
	}
	files, _ := deploy.ReadDir("deploy")
	for _, f := range files {
		data, _ := deploy.ReadFile("deploy/" + f.Name())
		put(f.Name(), data)
	}
	raw, _ := json.Marshal(conf)
	put("config.json", raw)
	self, _ := os.Executable()
	self, _ = filepath.EvalSymlinks(self)
	found := false
	for _, arch := range []string{"amd64", "arm64"} {
		if data, err := os.ReadFile(filepath.Join(filepath.Dir(self), "candyroute-node-"+arch)); err == nil {
			put("candyroute-node-"+arch, data)
			found = true
		}
	}
	if !found {
		return nil, errors.New("candyroute-node-amd64 isn't next to candyroute-admin; build both with server/build.sh")
	}
	err := t.Close()
	return b.Bytes(), err
}

func check(s *State, ids []string) error {
	var all []*Known
	for _, k := range s.Servers {
		if len(ids) == 0 || slices.Contains(ids, k.ID) {
			all = append(all, k)
		}
	}
	if len(all) == 0 {
		return errors.New("no such server")
	}
	text := make([]string, len(all))
	var wait sync.WaitGroup
	for i, k := range all {
		wait.Add(1)
		go func() { defer wait.Done(); text[i] = examine(s, k) }()
	}
	wait.Wait()
	bad := 0
	for i, k := range all {
		fmt.Print(text[i])
		if !k.Passed {
			bad++
		}
	}
	if err := s.save(); err != nil {
		return err
	}
	if bad > 0 {
		return fmt.Errorf("%d of %d servers failed, and stay off the list until they pass", bad, len(all))
	}
	return nil
}

func publish(s *State, a []string) error {
	f := flag.NewFlagSet("publish", flag.ContinueOnError)
	out, days := f.String("out", "network/servers.json", ""), f.Int("days", 30, "")
	contact := f.String("contact", s.Contact, "")
	if err := f.Parse(a); err != nil {
		return err
	}
	if *days < 1 || *days > 90 {
		return errors.New("--days: 1 to 90")
	}
	s.Contact = *contact
	if len(s.Servers) > 0 {
		if err := check(s, nil); err != nil {
			fmt.Println(err)
		}
	}
	k, err := openKeys(filepath.Join(dir, "keys.json"), passphrase("Passphrase"))
	if err != nil {
		return err
	}
	l := proto.List{V: 1, Serial: max(s.Serial+1, time.Now().Unix()), Expires: time.Now().Add(time.Duration(*days) * 24 * time.Hour).UTC().Truncate(time.Second), Access: s.Access, Contact: s.Contact, Servers: []proto.Server{}}
	for _, v := range s.Servers {
		if v.Passed && time.Since(v.When) < time.Hour {
			l.Servers = append(l.Servers, v.Server)
		}
	}
	file, err := proto.SignList(l, k.list())
	if err != nil {
		return err
	}
	if _, err := proto.OpenList(file, s.ListPub, time.Now()); err != nil {
		return err
	}
	if err := os.MkdirAll(filepath.Dir(*out), 0o755); err != nil {
		return err
	}
	if err := os.WriteFile(*out, append(file, '\n'), 0o644); err != nil {
		return err
	}
	s.Serial = l.Serial
	fmt.Printf("%s lists %d of %d servers and is good until %s. Upload it (commit and push), and publish again before then.\n", *out, len(l.Servers), len(s.Servers), l.Expires.Format("2 January 2006"))
	return s.save()
}

func list(s *State) {
	mark := func(k *Known) string {
		switch {
		case k.When.IsZero():
			return "not tested yet"
		case k.Passed:
			return "passed every test on " + k.When.Format("2 January, 15:04")
		}
		return "FAILED on " + k.When.Format("2 January, 15:04") + ": " + strings.Join(k.Failed, "; ")
	}
	shown := map[string]bool{}
	for _, l := range launch {
		n := 0
		for _, k := range s.Servers {
			if k.Country == l.code {
				if n++; n == 1 {
					fmt.Println(l.name)
				}
				shown[k.ID] = true
				fmt.Printf("  %-12s %s, %s: %s\n", k.ID, k.City, k.Provider, mark(k))
			}
		}
		if n == 0 {
			fmt.Println(l.name + ": no server yet")
		}
	}
	for _, k := range s.Servers {
		if !shown[k.ID] {
			fmt.Printf("%s\n  %-12s %s, %s: %s\n", k.Name, k.ID, k.City, k.Provider, mark(k))
		}
	}
}

func pass(s *State, key string, a []string) error {
	f := flag.NewFlagSet("pass", flag.ContinueOnError)
	days := f.Int("days", 90, "")
	if err := f.Parse(a); err != nil {
		return err
	}
	if !proto.ValidKey(key) {
		return errors.New("that isn't a device key; CandyRoute shows it under Servers")
	}
	if *days < 1 || *days > 366 {
		return errors.New("--days: 1 to 366")
	}
	k, err := openKeys(filepath.Join(dir, "keys.json"), passphrase("Passphrase"))
	if err != nil {
		return err
	}
	id := make([]byte, 6)
	_, _ = rand.Read(id)
	p := proto.Pass{ID: hex.EncodeToString(id), Key: key, Expires: time.Now().Add(time.Duration(*days) * 24 * time.Hour).Unix()}
	fmt.Fprintf(os.Stderr, "Good for this one device for %d days. To take it back: candyroute-admin revoke %s\n", *days, p.ID)
	fmt.Println(proto.SignPass(p, k.pass()))
	return nil
}

func revoke(s *State, ids []string) error {
	for _, id := range ids {
		if b, err := hex.DecodeString(id); err != nil || len(b) != 6 {
			return errors.New(id + " isn't a pass id")
		}
		if !slices.Contains(s.Revoked, id) {
			s.Revoked = append(s.Revoked, id)
		}
	}
	if err := s.save(); err != nil {
		return err
	}
	bad := 0
	for _, k := range s.Servers {
		if _, err := ssh(k, "cat > /etc/candyroute-node/revoked.new && chgrp candyroute-node /etc/candyroute-node/revoked.new && chmod 640 /etc/candyroute-node/revoked.new && mv /etc/candyroute-node/revoked.new /etc/candyroute-node/revoked", []byte(strings.Join(s.Revoked, "\n")+"\n")); err != nil {
			fmt.Println(k.ID + " couldn't be told: " + err.Error())
			bad++
		}
	}
	if bad > 0 {
		return errors.New("run revoke again when those servers answer")
	}
	fmt.Println("Taken back on every server, within 15 seconds.")
	return nil
}

func watch(s *State) error {
	last := map[string]string{}
	for {
		for _, k := range s.Servers {
			now := "answers"
			if h, err := health(k); err != nil {
				now = "DOES NOT ANSWER: " + err.Error()
			} else if !h.Accepting {
				now = "is full"
			} else if h.Load >= 80 {
				now = "is busy"
			}
			if now != last[k.ID] {
				fmt.Printf("%s  %s %s\n", time.Now().Format("2006-01-02 15:04"), k.ID, now)
				last[k.ID] = now
			}
		}
		time.Sleep(time.Minute)
	}
}

func remove(s *State, id string, a []string) error {
	k := s.find(id)
	if k == nil {
		return errors.New("no such server")
	}
	if slices.Contains(a, "--wipe") {
		if _, err := ssh(k, "candyroute-setup --remove; rm -f /usr/local/sbin/candyroute-setup", nil); err != nil {
			return err
		}
	}
	s.Servers = slices.DeleteFunc(s.Servers, func(o *Known) bool { return o == k })
	fmt.Println("Removed. Run publish, so that apps stop using it.")
	return s.save()
}

func main() {
	a := os.Args[1:]
	if len(a) == 0 {
		fmt.Print(usage)
		os.Exit(2)
	}
	cmd, rest := a[0], a[1:]
	err := func() error {
		if cmd == "init" {
			f := flag.NewFlagSet("init", flag.ContinueOnError)
			open, app := f.Bool("open", false, ""), f.String("app", "", "")
			if err := f.Parse(rest); err != nil {
				return err
			}
			return initKeys(*open, *app)
		}
		s := &State{}
		if err := readJSON(filepath.Join(dir, "servers.json"), s); err != nil {
			return errors.New("run candyroute-admin init first")
		}
		first := ""
		if len(rest) > 0 {
			first = rest[0]
		}
		if first == "" && slices.Contains([]string{"add", "pass", "revoke", "remove"}, cmd) {
			return errors.New(cmd + " what? See candyroute-admin without anything")
		}
		switch cmd {
		case "add":
			return add(s, first, rest[1:])
		case "check":
			return check(s, rest)
		case "publish":
			return publish(s, rest)
		case "list":
			list(s)
			return nil
		case "pass":
			return pass(s, first, rest[1:])
		case "revoke":
			return revoke(s, rest)
		case "watch":
			return watch(s)
		case "remove":
			return remove(s, first, rest[1:])
		}
		fmt.Print(usage)
		return errors.New("no command " + cmd)
	}()
	if err != nil {
		fmt.Fprintln(os.Stderr, "candyroute-admin:", err)
		os.Exit(1)
	}
}
