// SPDX-License-Identifier: GPL-3.0-or-later

// Package proto holds what the app, the servers and the operator's tool agree
// on: the signed server list, access passes, and the small HTTPS API.
package proto

import (
	"crypto/ed25519"
	"encoding/base64"
	"encoding/json"
	"errors"
	"strings"
	"time"
)

// A signature is only good for the thing it was made for.
const (
	listContext = "candyroute-servers-v1\n"
	passContext = "candyroute-pass-v1\n"
	passPrefix  = "crp1."
)

// Server is one routing server that passed every check.
type Server struct {
	ID       string `json:"id"`      // "de-fra-1"
	Country  string `json:"country"` // ISO 3166, "DE"
	Name     string `json:"name"`    // "Germany"
	City     string `json:"city"`
	Provider string `json:"provider"`
	Host     string `json:"host"` // an address, so no name lookup can be forged
	API      int    `json:"api"`  // TCP, HTTPS
	Port     int    `json:"port"` // UDP, WireGuard
	Key      string `json:"key"`  // WireGuard public key
	Cert     string `json:"cert"` // the only certificate accepted, DER in base64
	Checked  string `json:"checked"`
	Evidence string `json:"evidence"` // what the location check measured
}

// List is what the app downloads.
type List struct {
	V       int       `json:"v"`
	Serial  int64     `json:"serial"` // only ever grows: an old list can't be played back
	Expires time.Time `json:"expires"`
	Access  string    `json:"access"`  // "pass" or "open"
	Contact string    `json:"contact"` // where to ask for a pass
	Servers []Server  `json:"servers"`
}

// Signed is the file itself. The payload stays exactly the bytes that were signed.
type Signed struct {
	Payload string `json:"payload"`
	Sig     string `json:"sig"`
}

func SignList(l List, key ed25519.PrivateKey) ([]byte, error) {
	raw, err := json.Marshal(l)
	if err != nil {
		return nil, err
	}
	sig := ed25519.Sign(key, append([]byte(listContext), raw...))
	return json.MarshalIndent(Signed{base64.StdEncoding.EncodeToString(raw), base64.StdEncoding.EncodeToString(sig)}, "", " ")
}

func OpenList(file []byte, key ed25519.PublicKey, now time.Time) (List, error) {
	var s Signed
	var l List
	if err := json.Unmarshal(file, &s); err != nil {
		return l, err
	}
	raw, err1 := base64.StdEncoding.DecodeString(s.Payload)
	sig, err2 := base64.StdEncoding.DecodeString(s.Sig)
	if err1 != nil || err2 != nil || len(key) != ed25519.PublicKeySize || !ed25519.Verify(key, append([]byte(listContext), raw...), sig) {
		return l, errors.New("the signature is wrong")
	}
	if err := json.Unmarshal(raw, &l); err != nil {
		return List{}, err
	}
	if now.After(l.Expires) {
		return List{}, errors.New("the list has expired")
	}
	return l, nil
}

// Pass lets one device use the servers. It names the device's public key, so
// it is worthless to anyone without that device's private key, and it holds
// nothing about the person.
type Pass struct {
	ID      string `json:"id"` // random, for taking it back
	Key     string `json:"key"`
	Expires int64  `json:"exp"`
}

func SignPass(p Pass, key ed25519.PrivateKey) string {
	raw, _ := json.Marshal(p)
	b := base64.RawURLEncoding
	return passPrefix + b.EncodeToString(raw) + "." + b.EncodeToString(ed25519.Sign(key, append([]byte(passContext), raw...)))
}

func OpenPass(text string, key ed25519.PublicKey, now time.Time) (Pass, error) {
	var p Pass
	parts := strings.Split(strings.TrimPrefix(text, passPrefix), ".")
	if !strings.HasPrefix(text, passPrefix) || len(parts) != 2 || len(text) > 1024 {
		return p, errors.New("not a pass")
	}
	raw, err1 := base64.RawURLEncoding.DecodeString(parts[0])
	sig, err2 := base64.RawURLEncoding.DecodeString(parts[1])
	if err1 != nil || err2 != nil || len(key) != ed25519.PublicKeySize || !ed25519.Verify(key, append([]byte(passContext), raw...), sig) {
		return p, errors.New("the pass isn't genuine")
	}
	if err := json.Unmarshal(raw, &p); err != nil {
		return Pass{}, errors.New("not a pass")
	}
	if now.Unix() >= p.Expires {
		return Pass{}, errors.New("the pass has expired")
	}
	return p, nil
}

// ValidKey reports whether s is a WireGuard key in its one canonical spelling.
func ValidKey(s string) bool {
	b, err := base64.StdEncoding.Strict().DecodeString(s)
	return err == nil && len(b) == 32 && base64.StdEncoding.EncodeToString(b) == s
}

// CertName is the name in a server's certificate.
func CertName(id string) string { return id + ".candyroute.internal" }

// SessionRequest asks a server to accept a device's tunnel for a while.
type SessionRequest struct {
	Key  string `json:"key"`
	Pass string `json:"pass,omitempty"`
}

type SessionReply struct {
	Address string `json:"address"` // inside the tunnel
	MTU     int    `json:"mtu"`
	Idle    int    `json:"idle"` // seconds of silence after which the server forgets the device
}

// Health says nothing about anyone: the load is rounded to tens.
type Health struct {
	V         int    `json:"v"`
	ID        string `json:"id"`
	Load      int    `json:"load"`
	Accepting bool   `json:"accepting"`
}

type Refusal struct {
	Error string `json:"error"`
}
