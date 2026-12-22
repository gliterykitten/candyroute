// SPDX-License-Identifier: GPL-3.0-or-later

// candyroute-node is what runs on a CandyRoute routing server.
//
//	init      make this server's keys and certificate (once, as root)
//	up        create the tunnel interface and the firewall (as root)
//	serve     answer the app over HTTPS and admit devices (without root)
//	down      take the interface and the firewall away
//	status    how it is doing, in numbers only
//	audit     check this server's own security
//	selftest  send real traffic through the tunnel, also traffic that must fail
//	where     round-trip times to known places, to check the location
//
// It never writes down who uses it. Devices are kept in memory, by their
// tunnel key, and forgotten after a minute and a half of silence.
package main

import (
	"crypto/ecdsa"
	"crypto/elliptic"
	"crypto/rand"
	"crypto/x509"
	"crypto/x509/pkix"
	"encoding/base64"
	"encoding/json"
	"encoding/pem"
	"errors"
	"fmt"
	"math/big"
	"net/netip"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"strings"
	"time"

	"github.com/gliterykitten/candyroute/server/proto"
)

const ifName = "candynode"

// Config is /etc/candyroute-node/config.json.
type Config struct {
	ID        string   `json:"id"`
	API       int      `json:"api"`
	Port      int      `json:"port"`
	WAN       string   `json:"wan"`
	Subnet    string   `json:"subnet"`
	Access    string   `json:"access"`    // "pass" or "open"
	AccessKey string   `json:"accessKey"` // passes must be signed with this one
	Capacity  int      `json:"capacity"`
	SSHPorts  []int    `json:"sshPorts"`
	SSHFrom   []string `json:"sshFrom"` // empty: from anywhere, still only with a key
	MTU       int      `json:"mtu"`
	dir       string
	net       netip.Prefix
	accessPub []byte
}

var idRule = regexp.MustCompile(`^[a-z0-9]([a-z0-9-]{0,30}[a-z0-9])?$`)
var devRule = regexp.MustCompile(`^[A-Za-z0-9_.-]{1,15}$`)

func load(dir string) (*Config, error) {
	raw, err := os.ReadFile(filepath.Join(dir, "config.json"))
	if err != nil {
		return nil, err
	}
	c := &Config{API: 443, Port: 51820, Subnet: "10.87.0.0/20", Access: "pass", Capacity: 200, SSHPorts: []int{22}, MTU: 1420, dir: dir}
	d := json.NewDecoder(strings.NewReader(string(raw)))
	d.DisallowUnknownFields()
	if err := d.Decode(c); err != nil {
		return nil, fmt.Errorf("config.json: %w", err)
	}
	return c, c.check()
}

func (c *Config) check() error {
	var err error
	if !idRule.MatchString(c.ID) {
		return errors.New("id: small letters, digits and dashes")
	}
	if !devRule.MatchString(c.WAN) {
		return errors.New("wan: not a network device")
	}
	if c.net, err = netip.ParsePrefix(c.Subnet); err != nil || !c.net.Addr().Is4() || !c.net.Addr().IsPrivate() || c.net.Bits() < 16 || c.net.Bits() > 28 || c.net.Masked() != c.net {
		return errors.New("subnet: a private IPv4 network from /16 to /28")
	}
	for _, p := range append([]int{c.API, c.Port}, c.SSHPorts...) {
		if p < 1 || p > 65535 {
			return errors.New("ports: 1 to 65535")
		}
	}
	for _, f := range c.SSHFrom {
		if _, e := netip.ParsePrefix(f); e != nil {
			return errors.New("sshFrom: networks such as 203.0.113.7/32")
		}
	}
	if c.Capacity < 1 || c.Capacity > (1<<(32-c.net.Bits()))-3 {
		return errors.New("capacity: more than the subnet holds")
	}
	if c.MTU < 1280 || c.MTU > 1420 {
		return errors.New("mtu: 1280 to 1420")
	}
	switch c.Access {
	case "open":
	case "pass":
		if c.accessPub, err = base64.StdEncoding.DecodeString(c.AccessKey); err != nil || len(c.accessPub) != 32 {
			return errors.New("accessKey: missing or wrong, so no pass could be checked")
		}
	default:
		return errors.New(`access: "pass" or "open"`)
	}
	return nil
}

// gateway is the server's own address in the tunnel.
func (c *Config) gateway() netip.Addr { return c.net.Addr().Next() }

func run(input string, name string, args ...string) (string, error) {
	cmd := exec.Command(name, args...)
	cmd.Env = []string{"PATH=/usr/sbin:/usr/bin:/sbin:/bin:/usr/local/bin", "LC_ALL=C"}
	cmd.Stdin = strings.NewReader(input)
	out, err := cmd.CombinedOutput()
	text := strings.TrimSpace(string(out))
	if err != nil {
		return text, fmt.Errorf("%s: %w: %s", name, err, text)
	}
	return text, nil
}

// makeKeys never overwrites: a server's identity is made once.
func makeKeys(c *Config) error {
	if _, err := os.Stat(filepath.Join(c.dir, "wg.key")); errors.Is(err, os.ErrNotExist) {
		key, err := run("", "wg", "genkey")
		if err != nil {
			return err
		}
		if err := os.WriteFile(filepath.Join(c.dir, "wg.key"), []byte(key+"\n"), 0o600); err != nil {
			return err
		}
	}
	if _, err := os.Stat(filepath.Join(c.dir, "tls.crt")); err == nil {
		return nil
	}
	key, err := ecdsa.GenerateKey(elliptic.P256(), rand.Reader)
	if err != nil {
		return err
	}
	serial, _ := rand.Int(rand.Reader, new(big.Int).Lsh(big.NewInt(1), 120))
	name := proto.CertName(c.ID)
	t := x509.Certificate{SerialNumber: serial, Subject: pkix.Name{CommonName: name}, DNSNames: []string{name},
		NotBefore: time.Now().Add(-time.Hour), NotAfter: time.Now().AddDate(2, 0, 0), BasicConstraintsValid: true,
		KeyUsage: x509.KeyUsageDigitalSignature, ExtKeyUsage: []x509.ExtKeyUsage{x509.ExtKeyUsageServerAuth}}
	der, err := x509.CreateCertificate(rand.Reader, &t, &t, &key.PublicKey, key)
	if err != nil {
		return err
	}
	raw, err := x509.MarshalPKCS8PrivateKey(key)
	if err != nil {
		return err
	}
	if err := os.WriteFile(filepath.Join(c.dir, "tls.key"), pem.EncodeToMemory(&pem.Block{Type: "PRIVATE KEY", Bytes: raw}), 0o600); err != nil {
		return err
	}
	return os.WriteFile(filepath.Join(c.dir, "tls.crt"), pem.EncodeToMemory(&pem.Block{Type: "CERTIFICATE", Bytes: der}), 0o644)
}

// identity prints what the operator's tool puts into the signed list. No secrets.
func identity(c *Config) error {
	key, err := os.ReadFile(filepath.Join(c.dir, "wg.key"))
	if err != nil {
		return err
	}
	pub, err := run(string(key), "wg", "pubkey")
	if err != nil {
		return err
	}
	text, err := os.ReadFile(filepath.Join(c.dir, "tls.crt"))
	if err != nil {
		return err
	}
	b, _ := pem.Decode(text)
	if b == nil {
		return errors.New("tls.crt is damaged")
	}
	return json.NewEncoder(os.Stdout).Encode(map[string]any{"id": c.ID, "api": c.API, "port": c.Port, "key": pub, "cert": base64.StdEncoding.EncodeToString(b.Bytes)})
}

func up(c *Config) error {
	// the firewall first: there is no moment without it
	if _, err := run(firewall(c), "nft", "-f", "-"); err != nil {
		return err
	}
	if _, err := run("", "ip", "link", "show", ifName); err != nil {
		if _, err := run("", "ip", "link", "add", ifName, "type", "wireguard"); err != nil {
			if _, e := run("", "wireguard-go", ifName); e != nil {
				return err
			}
		}
	}
	key, err := os.ReadFile(filepath.Join(c.dir, "wg.key"))
	if err != nil {
		return err
	}
	if _, err := run(fmt.Sprintf("[Interface]\nPrivateKey = %s\nListenPort = %d\n", strings.TrimSpace(string(key)), c.Port), "wg", "setconf", ifName, "/dev/stdin"); err != nil {
		return err
	}
	for _, a := range [][]string{
		{"-4", "addr", "replace", fmt.Sprintf("%s/%d", c.gateway(), c.net.Bits()), "dev", ifName},
		{"link", "set", ifName, "mtu", fmt.Sprint(c.MTU), "up"},
	} {
		if _, err := run("", "ip", a...); err != nil {
			return err
		}
	}
	return nil
}

func down() {
	_, _ = run("", "ip", "link", "del", ifName)
	_, _ = run("", "nft", "delete", "table", "inet", ifName)
}

func main() {
	dir := "/etc/candyroute-node"
	args := os.Args[1:]
	if len(args) > 1 && args[0] == "--config" {
		dir, args = args[1], args[2:]
	}
	if len(args) != 1 {
		fmt.Fprintln(os.Stderr, "usage: candyroute-node [--config DIR] init|identity|up|serve|down|status|audit|selftest|where|firewall")
		os.Exit(2)
	}
	if args[0] == "where" { // needs no configuration
		_ = json.NewEncoder(os.Stdout).Encode(where())
		return
	}
	c, err := load(dir)
	if err == nil {
		switch args[0] {
		case "init":
			if err = makeKeys(c); err == nil {
				err = identity(c)
			}
		case "identity":
			err = identity(c)
		case "up":
			err = up(c)
		case "down":
			down()
		case "serve":
			err = serve(c)
		case "status":
			err = status()
		case "firewall":
			fmt.Print(firewall(c))
		case "audit":
			err = report(audit(c))
		case "selftest":
			err = report(selftest(c))
		default:
			err = errors.New("unknown command " + args[0])
		}
	}
	if err != nil {
		fmt.Fprintln(os.Stderr, "candyroute-node:", err)
		os.Exit(1)
	}
}
