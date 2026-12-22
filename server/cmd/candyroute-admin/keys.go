// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"bufio"
	"crypto/aes"
	"crypto/cipher"
	"crypto/ed25519"
	"crypto/pbkdf2"
	"crypto/rand"
	"crypto/sha256"
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
)

// Keys are the two secrets everything rests on. They never leave this
// computer, and lie on its disk only encrypted with a passphrase.
type Keys struct {
	List []byte `json:"list"` // signs the server list
	Pass []byte `json:"pass"` // signs passes
}

func (k Keys) list() ed25519.PrivateKey { return ed25519.NewKeyFromSeed(k.List) }
func (k Keys) pass() ed25519.PrivateKey { return ed25519.NewKeyFromSeed(k.Pass) }

const rounds = 600000

type box struct {
	Rounds int    `json:"rounds"`
	Salt   []byte `json:"salt"`
	Nonce  []byte `json:"nonce"`
	Data   []byte `json:"data"`
}

func sealer(phrase string, salt []byte, n int) (cipher.AEAD, error) {
	k, err := pbkdf2.Key(sha256.New, phrase, salt, n, 32)
	if err != nil {
		return nil, err
	}
	b, err := aes.NewCipher(k)
	if err != nil {
		return nil, err
	}
	return cipher.NewGCM(b)
}

func saveKeys(path string, k Keys, phrase string) error {
	b := box{Rounds: rounds, Salt: make([]byte, 16), Nonce: make([]byte, 12)}
	_, _ = rand.Read(b.Salt)
	_, _ = rand.Read(b.Nonce)
	s, err := sealer(phrase, b.Salt, b.Rounds)
	if err != nil {
		return err
	}
	raw, _ := json.Marshal(k)
	b.Data = s.Seal(nil, b.Nonce, raw, nil)
	return writeJSON(path, b)
}

func openKeys(path, phrase string) (Keys, error) {
	var b box
	var k Keys
	if err := readJSON(path, &b); err != nil {
		return k, errors.New("there are no keys yet; run candyroute-admin init")
	}
	if b.Rounds < 100000 || len(b.Nonce) != 12 {
		return k, errors.New("keys.json is damaged")
	}
	s, err := sealer(phrase, b.Salt, b.Rounds)
	if err != nil {
		return k, err
	}
	raw, err := s.Open(nil, b.Nonce, b.Data, nil)
	if err != nil {
		return k, errors.New("wrong passphrase")
	}
	return k, json.Unmarshal(raw, &k)
}

var typed = bufio.NewReader(os.Stdin)

func passphrase(ask string) string {
	if v := os.Getenv("CANDYROUTE_ADMIN_PASSPHRASE"); v != "" {
		return v
	}
	echo := func(how string) { c := exec.Command("stty", how); c.Stdin = os.Stdin; _ = c.Run() }
	fmt.Fprint(os.Stderr, ask+": ")
	echo("-echo")
	defer echo("echo")
	s, _ := typed.ReadString('\n')
	fmt.Fprintln(os.Stderr)
	return strings.TrimRight(s, "\r\n")
}

func writeJSON(path string, v any) error {
	raw, err := json.MarshalIndent(v, "", " ")
	if err != nil {
		return err
	}
	if err := os.MkdirAll(filepath.Dir(path), 0o700); err != nil {
		return err
	}
	if err := os.WriteFile(path+".new", append(raw, '\n'), 0o600); err != nil {
		return err
	}
	return os.Rename(path+".new", path)
}

func readJSON(path string, v any) error {
	raw, err := os.ReadFile(path)
	if err != nil {
		return err
	}
	return json.Unmarshal(raw, v)
}
