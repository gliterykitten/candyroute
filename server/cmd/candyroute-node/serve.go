// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"context"
	"crypto/sha256"
	"crypto/tls"
	"encoding/binary"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"log"
	"net"
	"net/http"
	"net/netip"
	"os"
	"os/signal"
	"path/filepath"
	"runtime"
	"strconv"
	"strings"
	"sync"
	"syscall"
	"time"

	"github.com/gliterykitten/candyroute/server/proto"
)

const (
	idleAfter  = 90 * time.Second // the app sends a sign of life every 25 s
	sweepEvery = 15 * time.Second
	statusFile = "/run/candyroute-node/status.json"
)

type device struct {
	addr   netip.Addr
	passID string
	until  time.Time // the pass's end
	rx     uint64
	heard  time.Time
}

// tunnel is the kernel's side, apart so that tests can do without one.
type tunnel interface {
	add(key string, addr netip.Addr) error
	remove(key string) error
	received() (map[string]uint64, error) // bytes per device
}

type wireguard struct{}

func (wireguard) add(key string, a netip.Addr) error {
	_, err := run("", "wg", "set", ifName, "peer", key, "allowed-ips", a.String()+"/32")
	return err
}
func (wireguard) remove(key string) error {
	_, err := run("", "wg", "set", ifName, "peer", key, "remove")
	return err
}
func (wireguard) received() (map[string]uint64, error) {
	out, err := run("", "wg", "show", ifName, "transfer")
	m := map[string]uint64{}
	for _, line := range strings.Split(out, "\n") {
		if f := strings.Fields(line); len(f) == 3 {
			m[f[0]], _ = strconv.ParseUint(f[1], 10, 64)
		}
	}
	return m, err
}

// Node admits devices. Everything it knows is in here, and only in memory.
type Node struct {
	c        *Config
	wg       tunnel
	now      func() time.Time
	mu       sync.Mutex
	devices  map[string]*device
	taken    map[netip.Addr]string
	tries    map[netip.Addr]*bucket
	counts   map[string]int // what happened, never who
	revoked  map[string]bool
	revokedT time.Time
	started  time.Time
}

func newNode(c *Config, wg tunnel, now func() time.Time) *Node {
	return &Node{c: c, wg: wg, now: now, devices: map[string]*device{}, taken: map[netip.Addr]string{}, tries: map[netip.Addr]*bucket{}, counts: map[string]int{}, revoked: map[string]bool{}, started: now()}
}

type bucket struct {
	left float64
	at   time.Time
}

// allow lets each address do a few things a minute. n.mu is held.
func (n *Node) allow(a netip.Addr, cost float64) bool {
	const most, perSecond = 60, 1
	now := n.now()
	b := n.tries[a]
	if b == nil {
		if len(n.tries) >= 100000 {
			return false
		}
		b = &bucket{most, now}
		n.tries[a] = b
	}
	b.left = min(most, b.left+now.Sub(b.at).Seconds()*perSecond)
	b.at = now
	if b.left < cost {
		return false
	}
	b.left -= cost
	return true
}

// address prefers the same one for the same key, so a restart goes unnoticed.
func (n *Node) address(key string) (netip.Addr, bool) {
	size := uint32(1) << (32 - n.c.net.Bits())
	base := binary.BigEndian.Uint32(n.c.net.Addr().AsSlice())
	h := sha256.Sum256([]byte(key))
	at := binary.BigEndian.Uint32(h[:])
	for i := uint32(0); i < size; i++ {
		off := (at + i) % size
		if off < 2 || off == size-1 { // the network, the server, broadcast
			continue
		}
		a := netip.AddrFrom4([4]byte(binary.BigEndian.AppendUint32(nil, base+off)))
		if _, used := n.taken[a]; !used {
			return a, true
		}
	}
	return netip.Addr{}, false
}

type refusal struct {
	code int
	why  string
}

func (n *Node) admit(q proto.SessionRequest) (proto.SessionReply, *refusal) {
	no := func(code int, count, why string) (proto.SessionReply, *refusal) {
		n.counts[count]++
		return proto.SessionReply{}, &refusal{code, why}
	}
	if !proto.ValidKey(q.Key) {
		return no(400, "malformed", "that isn't a device key")
	}
	d := &device{heard: n.now()}
	if n.c.Access == "pass" {
		p, err := proto.OpenPass(q.Pass, n.c.accessPub, n.now())
		if err != nil {
			return no(403, "refused", err.Error())
		}
		if p.Key != q.Key {
			return no(403, "refused", "the pass is for another device")
		}
		if n.revoked[p.ID] {
			return no(403, "refused", "the pass was taken back")
		}
		d.passID, d.until = p.ID, time.Unix(p.Expires, 0)
	}
	reply := func(a netip.Addr) (proto.SessionReply, *refusal) {
		return proto.SessionReply{Address: a.String(), MTU: n.c.MTU, Idle: int(idleAfter.Seconds())}, nil
	}
	if old := n.devices[q.Key]; old != nil { // asked again: the same answer
		old.heard, old.passID, old.until = d.heard, d.passID, d.until
		return reply(old.addr)
	}
	if len(n.devices) >= n.c.Capacity {
		return no(503, "full", "this server is full")
	}
	a, ok := n.address(q.Key)
	if !ok {
		return no(503, "full", "this server is full")
	}
	if err := n.wg.add(q.Key, a); err != nil {
		log.Print("a device could not be added to the tunnel") // not why: the reason would hold its key
		return no(500, "failed", "the tunnel couldn't be set up")
	}
	d.addr = a
	n.devices[q.Key], n.taken[a] = d, q.Key
	n.counts["admitted"]++
	return reply(a)
}

// sweep forgets devices that went quiet, and those whose pass ended.
func (n *Node) sweep() {
	n.mu.Lock()
	defer n.mu.Unlock()
	n.readRevoked()
	rx, err := n.wg.received()
	now := n.now()
	for key, d := range n.devices {
		if err == nil && rx[key] > d.rx {
			d.rx, d.heard = rx[key], now
		}
		if now.Sub(d.heard) < idleAfter && (d.until.IsZero() || now.Before(d.until)) && !n.revoked[d.passID] {
			continue
		}
		if e := n.wg.remove(key); e == nil {
			delete(n.devices, key)
			delete(n.taken, d.addr)
		}
	}
	for a, b := range n.tries {
		if now.Sub(b.at) > time.Minute {
			delete(n.tries, a)
		}
	}
}

func (n *Node) readRevoked() {
	path := filepath.Join(n.c.dir, "revoked")
	st, err := os.Stat(path)
	if err != nil || st.ModTime().Equal(n.revokedT) {
		return
	}
	raw, err := os.ReadFile(path)
	if err != nil {
		return
	}
	n.revokedT, n.revoked = st.ModTime(), map[string]bool{}
	for _, id := range strings.Fields(string(raw)) {
		n.revoked[id] = true
	}
}

func (n *Node) load() int {
	used := float64(len(n.devices)) / float64(n.c.Capacity)
	if raw, err := os.ReadFile("/proc/loadavg"); err == nil {
		if v, err := strconv.ParseFloat(strings.Fields(string(raw))[0], 64); err == nil {
			used = max(used, v/float64(runtime.NumCPU()))
		}
	}
	return min(100, int(used*10+0.5)*10)
}

func (n *Node) ServeHTTP(w http.ResponseWriter, r *http.Request) {
	say := func(code int, v any) {
		w.Header().Set("Content-Type", "application/json")
		w.Header().Set("Cache-Control", "no-store")
		w.WriteHeader(code)
		_ = json.NewEncoder(w).Encode(v)
	}
	ap, err := netip.ParseAddrPort(r.RemoteAddr)
	if err != nil {
		say(400, proto.Refusal{Error: "bad request"})
		return
	}
	from := ap.Addr().Unmap()
	if from.Is6() { // one household, not one of its 2^64 addresses
		p, _ := from.Prefix(64)
		from = p.Addr()
	}
	n.mu.Lock()
	defer n.mu.Unlock()
	switch {
	case r.Method == http.MethodGet && r.URL.Path == "/v1/health":
		if !n.allow(from, 1) {
			n.counts["limited"]++
			say(429, proto.Refusal{Error: "too many requests, wait a minute"})
			return
		}
		say(200, proto.Health{V: 1, ID: n.c.ID, Load: n.load(), Accepting: len(n.devices) < n.c.Capacity})
	case r.Method == http.MethodPost && r.URL.Path == "/v1/session":
		if !n.allow(from, 5) {
			n.counts["limited"]++
			say(429, proto.Refusal{Error: "too many requests, wait a minute"})
			return
		}
		n.mu.Unlock() // a slow sender must not hold up the others
		raw, err := io.ReadAll(http.MaxBytesReader(w, r.Body, 4096))
		n.mu.Lock()
		var q proto.SessionRequest
		if err != nil || json.Unmarshal(raw, &q) != nil {
			n.counts["malformed"]++
			say(400, proto.Refusal{Error: "bad request"})
			return
		}
		a, no := n.admit(q)
		if no != nil {
			say(no.code, proto.Refusal{Error: no.why})
			return
		}
		say(200, a)
	default:
		n.counts["malformed"]++
		say(404, proto.Refusal{Error: "nothing here"})
	}
}

// Status is all the operator ever sees: numbers.
type Status struct {
	Updated time.Time      `json:"updated"`
	Started time.Time      `json:"started"`
	Devices int            `json:"devices"`
	Load    int            `json:"load"`
	Counts  map[string]int `json:"counts"`
	Unusual bool           `json:"unusual"`
}

func (n *Node) status() Status {
	n.mu.Lock()
	defer n.mu.Unlock()
	counts := map[string]int{}
	for k, v := range n.counts {
		counts[k] = v
	}
	return Status{n.now().UTC(), n.started.UTC(), len(n.devices), n.load(), counts, false}
}

// slots limits how many connections are open at once.
type slots struct {
	net.Listener
	free chan struct{}
}
type held struct {
	net.Conn
	once sync.Once
	free chan struct{}
}

func (s slots) Accept() (net.Conn, error) {
	s.free <- struct{}{}
	c, err := s.Listener.Accept()
	if err != nil {
		<-s.free
		return nil, err
	}
	return &held{Conn: c, free: s.free}, nil
}
func (h *held) Close() error {
	err := h.Conn.Close()
	h.once.Do(func() { <-h.free })
	return err
}

func tlsConfig(cert tls.Certificate) *tls.Config {
	return &tls.Config{Certificates: []tls.Certificate{cert}, MinVersion: tls.VersionTLS13, NextProtos: []string{"http/1.1"}}
}

func serve(c *Config) error {
	log.SetFlags(0)
	cert, err := tls.LoadX509KeyPair(filepath.Join(c.dir, "tls.crt"), filepath.Join(c.dir, "tls.key"))
	if err != nil {
		return err
	}
	n := newNode(c, wireguard{}, time.Now)
	n.readRevoked()
	old, err := n.wg.received()
	if err != nil {
		return errors.New("the tunnel isn't up; run candyroute-node up first")
	}
	for key := range old { // left by a run before this one; the app asks again
		_ = n.wg.remove(key)
	}
	l, err := net.Listen("tcp", fmt.Sprintf(":%d", c.API))
	if err != nil {
		return err
	}
	s := &http.Server{Handler: n, TLSConfig: tlsConfig(cert), ReadHeaderTimeout: 5 * time.Second, ReadTimeout: 8 * time.Second, WriteTimeout: 8 * time.Second,
		IdleTimeout: 20 * time.Second, MaxHeaderBytes: 4096, ErrorLog: log.New(io.Discard, "", 0)} // its messages hold addresses
	s.TLSNextProto = map[string]func(*http.Server, *tls.Conn, http.Handler){}
	ctx, stop := signal.NotifyContext(context.Background(), syscall.SIGTERM, syscall.SIGINT)
	defer stop()
	go func() {
		t := time.NewTicker(sweepEvery)
		hour, before := n.now(), map[string]int{}
		for {
			n.sweep()
			st := n.status()
			since := func(k string) int { return st.Counts[k] - before[k] }
			st.Unusual = since("refused")+since("malformed")+since("limited") > 500
			if raw, err := json.Marshal(st); err == nil {
				if os.WriteFile(statusFile+".new", raw, 0o644) == nil {
					_ = os.Rename(statusFile+".new", statusFile)
				}
			}
			if n.now().Sub(hour) >= time.Hour {
				word := "last hour"
				if st.Unusual {
					word = "WARNING, unusually many refusals in the last hour"
				}
				log.Printf("%s: %d admitted, %d refused, %d malformed, %d rate limited, %d full", word, since("admitted"), since("refused"), since("malformed"), since("limited"), since("full"))
				hour, before = n.now(), st.Counts
			}
			select {
			case <-ctx.Done():
				_ = s.Close()
				return
			case <-t.C:
			}
		}
	}()
	log.Printf("%s is ready", c.ID)
	if err := s.ServeTLS(slots{l, make(chan struct{}, 1024)}, "", ""); !errors.Is(err, http.ErrServerClosed) {
		return err
	}
	for key := range n.devices {
		_ = n.wg.remove(key)
	}
	_ = os.Remove(statusFile)
	return nil
}

func status() error {
	raw, err := os.ReadFile(statusFile)
	if err != nil {
		return errors.New("not running")
	}
	fmt.Println(string(raw))
	return nil
}
