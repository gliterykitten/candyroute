// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"bytes"
	"os"
	"path/filepath"
	"testing"
)

func TestKeysAreEncrypted(t *testing.T) {
	path := filepath.Join(t.TempDir(), "keys.json")
	k := Keys{bytes.Repeat([]byte{7}, 32), bytes.Repeat([]byte{9}, 32)}
	if err := saveKeys(path, k, "correct horse"); err != nil {
		t.Fatal(err)
	}
	if _, err := openKeys(path, "wrong horse"); err == nil {
		t.Error("a wrong passphrase opened the keys")
	}
	if got, err := openKeys(path, "correct horse"); err != nil || !bytes.Equal(got.List, k.List) {
		t.Error("the keys didn't come back", err)
	}
	raw, _ := os.ReadFile(path)
	if bytes.Contains(raw, k.List) || bytes.Contains(raw, []byte("BwcHBwcH")) {
		t.Error("a key lies on the disk in the clear")
	}
	if st, _ := os.Stat(path); st.Mode().Perm() != 0o600 {
		t.Error("others can read the file")
	}
}

func TestLocate(t *testing.T) {
	city := func(code string) place {
		for _, l := range launch {
			if l.code == code {
				return l.city
			}
		}
		return place{}
	}
	frankfurt := map[string]float64{"eu-central-1": 0.9, "eu-west-3": 9.5, "eu-west-2": 13, "eu-north-1": 22, "us-east-1": 88}
	warsaw := map[string]float64{"eu-central-1": 19, "eu-west-3": 28, "eu-west-2": 31, "eu-north-1": 23, "us-east-1": 106}
	for _, c := range []struct {
		name, code string
		ms         map[string]float64
		good       bool
	}{
		{"Frankfurt is Frankfurt", "DE", frankfurt, true}, {"Warsaw is Warsaw", "PL", warsaw, true},
		{"Frankfurt sold as Warsaw", "PL", frankfurt, false}, {"Frankfurt sold as London", "GB", frankfurt, false}, {"Warsaw sold as Frankfurt", "DE", warsaw, false},
		{"Virginia sold as Paris", "FR", map[string]float64{"us-east-1": 1, "us-east-2": 12, "eu-west-3": 80}, false}, {"nothing measured", "DE", nil, false},
	} {
		if e, p := locate(city(c.code), c.ms); (p == "") != c.good {
			t.Errorf("%s: %q %q", c.name, e, p)
		}
	}
	if e, _ := locate(city("DE"), frankfurt); e != "0.9 ms from Frankfurt" {
		t.Error(e)
	}
}
