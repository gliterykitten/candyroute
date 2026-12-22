// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"encoding/json"
	"errors"
	"fmt"
	"net"
	"net/netip"
	"os"
	"path/filepath"
	"regexp"
	"strings"
	"sync"
	"time"
)

type Check struct {
	Name string `json:"name"`
	OK   bool   `json:"ok"`
	Note string `json:"note,omitempty"`
}

// report prints the checks and fails when one of them did.
func report(checks []Check) error {
	_ = json.NewEncoder(os.Stdout).Encode(checks)
	for _, c := range checks {
		if !c.OK {
			return errors.New("not every check passed")
		}
	}
	return nil
}

// audit looks at this server from the inside. It only reads.
func audit(c *Config) []Check {
	var out []Check
	add := func(name string, ok bool, note string) {
		if ok {
			note = ""
		}
		out = append(out, Check{name, ok, note})
	}

	ssh, err := run("", "sshd", "-T")
	has := func(line string) bool { return regexp.MustCompile("(?mi)^" + line + "$").MatchString(ssh) }
	add("SSH accepts keys only", err == nil && has("passwordauthentication no") && has("kbdinteractiveauthentication no") && has("permitemptypasswords no"), "password logins are still possible")
	add("root can't log in with a password", err == nil && !has("permitrootlogin yes"), "PermitRootLogin is yes")

	rules, err := run("", "nft", "list", "table", "inet", ifName)
	add("the firewall refuses by default", err == nil && strings.Contains(rules, "hook input priority filter; policy drop") && strings.Contains(rules, "hook forward priority filter; policy drop"), "its rules aren't loaded")

	allowed := map[string]bool{fmt.Sprintf("tcp %d", c.API): true, fmt.Sprintf("udp %d", c.Port): true, "udp 68": true, "udp 546": true}
	for _, p := range c.SSHPorts {
		allowed[fmt.Sprintf("tcp %d", p)] = true
	}
	open, err := run("", "ss", "-H", "-l", "-n", "-t", "-u")
	var extra []string
	for _, line := range strings.Split(open, "\n") {
		f := strings.Fields(line)
		if len(f) < 5 {
			continue
		}
		at := strings.LastIndex(f[4], ":")
		host := strings.Trim(strings.Split(f[4][:at], "%")[0], "[]")
		if a, e := netip.ParseAddr(host); e == nil && a.IsLoopback() {
			continue
		}
		if what := f[0] + " " + f[4][at+1:]; !allowed[what] {
			extra = append(extra, what)
		}
	}
	add("nothing else listens to the outside", err == nil && len(extra) == 0, "also listening: "+strings.Join(extra, ", "))

	secret := true
	for _, f := range []string{"wg.key", "tls.key"} {
		st, e := os.Stat(filepath.Join(c.dir, f))
		secret = secret && e == nil && st.Mode().Perm()&0o007 == 0
	}
	add("the server's keys are private", secret, "others can read them")

	user, err := run("", "systemctl", "show", "-p", "User", "--value", "candyroute-node")
	add("the service runs without root", err == nil && user != "" && user != "root", "it runs as root")

	up, _ := run("", "systemctl", "is-enabled", "unattended-upgrades")
	periodic, _ := run("", "apt-config", "dump", "APT::Periodic::Unattended-Upgrade")
	add("security updates install themselves", up == "enabled" && strings.Contains(periodic, `"1"`), "unattended-upgrades is off")
	todo, err := run("", "apt-get", "-s", "-qq", "upgrade")
	n := 0
	for _, line := range strings.Split(todo, "\n") {
		if strings.HasPrefix(line, "Inst ") && strings.Contains(strings.ToLower(line), "security") {
			n++
		}
	}
	add("no security update is waiting", err == nil && n == 0, fmt.Sprintf("%d waiting: apt-get upgrade", n))
	_, err = os.Stat("/run/reboot-required")
	add("no restart is waiting", err != nil, "an update needs a restart")

	keep, _ := os.ReadFile("/etc/systemd/journald.conf.d/candyroute.conf")
	add("system logs are deleted after a week", strings.Contains(string(keep), "MaxRetentionSec=7day"), "journald keeps them longer")
	synced, err := run("", "timedatectl", "show", "-p", "NTPSynchronized", "--value")
	add("the clock is right", err == nil && synced == "yes", "it isn't synchronised, so passes can't be judged")
	fw, _ := os.ReadFile("/proc/sys/net/ipv4/ip_forward")
	add("forwarding is on", strings.TrimSpace(string(fw)) == "1", "games' traffic can't pass")
	return out
}

// selftest makes a device of its own, in a network namespace of its own, and
// sends real packets through the tunnel: some must arrive, some must not.
func selftest(c *Config) []Check {
	const ns, dev = "candytest", "candytest0"
	clean := func() {
		_, _ = run("", "ip", "netns", "del", ns)
		_, _ = run("", "ip", "link", "del", dev)
	}
	clean()
	defer clean()
	fail := func(err error) []Check { return []Check{{"a test device could be set up", false, err.Error()}} }
	key, err := run("", "wg", "genkey")
	if err != nil {
		return fail(err)
	}
	pub, _ := run(key, "wg", "pubkey")
	serverKey, err := run("", "wg", "show", ifName, "public-key")
	if err != nil {
		return fail(err)
	}
	// an address no device gets: the last one before broadcast is only used here
	used, _ := run("", "wg", "show", ifName, "allowed-ips")
	a := c.gateway()
	for next := a.Next(); c.net.Contains(next.Next()); next = next.Next() {
		if !strings.Contains(used, next.String()+"/32") {
			a = next
		}
	}
	if _, err := run("", "wg", "set", ifName, "peer", pub, "allowed-ips", a.String()+"/32"); err != nil {
		return fail(err)
	}
	defer func() { _, _ = run("", "wg", "set", ifName, "peer", pub, "remove") }()
	conf := fmt.Sprintf("[Interface]\nPrivateKey = %s\n[Peer]\nPublicKey = %s\nEndpoint = 127.0.0.1:%d\nAllowedIPs = 0.0.0.0/0\n", key, serverKey, c.Port)
	if _, err := run("", "ip", "link", "add", dev, "type", "wireguard"); err != nil {
		if _, e := run("", "wireguard-go", dev); e != nil {
			return fail(err)
		}
	}
	for _, s := range []struct {
		in   string
		args []string
	}{
		{conf, []string{"wg", "setconf", dev, "/dev/stdin"}},
		{"", []string{"ip", "netns", "add", ns}},
		{"", []string{"ip", "link", "set", dev, "netns", ns}}, // its encrypted side stays out here
		{"", []string{"ip", "-n", ns, "addr", "add", a.String() + "/32", "dev", dev}},
		{"", []string{"ip", "-n", ns, "link", "set", dev, "mtu", fmt.Sprint(c.MTU), "up"}},
		{"", []string{"ip", "-n", ns, "route", "add", "default", "dev", dev}},
	} {
		if _, err := run(s.in, s.args[0], s.args[1:]...); err != nil {
			return fail(err)
		}
	}
	reach := func(host, port string) bool {
		_, err := run("", "ip", "netns", "exec", ns, "timeout", "4", "bash", "-c", "exec 3<>/dev/tcp/$0/$1", host, port)
		return err == nil
	}
	ping := func(host string) bool {
		_, err := run("", "ip", "netns", "exec", ns, "ping", "-c", "3", "-i", "0.3", "-W", "2", host)
		return err == nil
	}
	outside, port := "1.1.1.1", "443"
	if v := os.Getenv("CANDYROUTE_SELFTEST"); v != "" { // the test network has no 1.1.1.1
		outside, port, _ = strings.Cut(v, ":")
	}
	var api = fmt.Sprint(c.API)
	inner := "169.254.169.254"
	type try struct {
		name string
		want bool
		do   func() bool
	}
	tries := []try{
		{"the tunnel works", true, func() bool { return ping(c.gateway().String()) }},
		{"traffic reaches the internet through it", true, func() bool { return reach(outside, port) }},
		{"a device can't reach the provider's inner services", false, func() bool { return reach(inner, "80") }},
		{"a device can't reach this server's SSH", false, func() bool { return reach(c.gateway().String(), fmt.Sprint(c.SSHPorts[0])) }},
		{"a device can't reach this server's API from inside", false, func() bool { return reach(c.gateway().String(), api) }},
		{"a device can't send mail through it", false, func() bool { return reach(outside, "25") }},
	}
	out := make([]Check, len(tries))
	for i, t := range tries[:1] { // the first one also makes the handshake
		out[i] = Check{Name: t.name, OK: t.do() == t.want}
	}
	var wait sync.WaitGroup
	for i, t := range tries[1:] {
		wait.Add(1)
		go func() { defer wait.Done(); out[i+1] = Check{Name: t.name, OK: t.do() == t.want} }()
	}
	wait.Wait()
	return out
}

// References are data centres whose place is public knowledge.
var references = map[string]string{
	"eu-central-1": "Frankfurt", "eu-west-1": "Dublin", "eu-west-2": "London", "eu-west-3": "Paris", "eu-north-1": "Stockholm", "eu-south-1": "Milan", "eu-south-2": "Zaragoza", "eu-central-2": "Zurich",
	"us-east-1": "Virginia", "us-east-2": "Ohio", "us-west-1": "San Francisco", "us-west-2": "Oregon", "ca-central-1": "Montreal", "sa-east-1": "Sao Paulo",
	"me-south-1": "Bahrain", "me-central-1": "Dubai", "af-south-1": "Cape Town", "ap-south-1": "Mumbai", "ap-southeast-1": "Singapore", "ap-southeast-2": "Sydney", "ap-northeast-1": "Tokyo", "ap-northeast-2": "Seoul",
}

// where measures the quickest TCP handshake with each of them, in milliseconds.
func where() map[string]float64 {
	out := map[string]float64{}
	var mu sync.Mutex
	var wait sync.WaitGroup
	for region := range references {
		wait.Add(1)
		go func() {
			defer wait.Done()
			ips, err := net.LookupIP("dynamodb." + region + ".amazonaws.com")
			if err != nil {
				return
			}
			best := -1.0
			for i := range 8 {
				ip := ips[i%len(ips)]
				if ip.To4() == nil {
					continue
				}
				t := time.Now()
				conn, err := net.DialTimeout("tcp", net.JoinHostPort(ip.String(), "443"), 2*time.Second)
				if err != nil {
					continue
				}
				if ms := float64(time.Since(t).Microseconds()) / 1000; best < 0 || ms < best {
					best = ms
				}
				_ = conn.Close()
				time.Sleep(100 * time.Millisecond)
			}
			if best >= 0 {
				mu.Lock()
				out[region] = best
				mu.Unlock()
			}
		}()
	}
	wait.Wait()
	return out
}
