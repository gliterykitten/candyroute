// SPDX-License-Identifier: GPL-3.0-or-later
package proto

import (
	"bytes"
	"crypto/ed25519"
	"strings"
	"testing"
	"time"
)

func TestList(t *testing.T) {
	pub, key, _ := ed25519.GenerateKey(nil)
	other, otherKey, _ := ed25519.GenerateKey(nil)
	now := time.Now()
	file, err := SignList(List{V: 1, Serial: 5, Expires: now.Add(time.Hour), Servers: []Server{{ID: "de-1"}}}, key)
	if err != nil {
		t.Fatal(err)
	}
	if l, err := OpenList(file, pub, now); err != nil || l.Servers[0].ID != "de-1" {
		t.Fatal("a good list was refused", err)
	}
	if _, err := OpenList(file, other, now); err == nil {
		t.Error("another key's signature was accepted")
	}
	if _, err := OpenList(file, pub, now.Add(2*time.Hour)); err == nil {
		t.Error("an expired list was accepted")
	}
	forged, _ := SignList(List{V: 1, Expires: now.Add(time.Hour)}, otherKey)
	if _, err := OpenList(forged, pub, now); err == nil {
		t.Error("a list signed by someone else was accepted")
	}
	at := bytes.Index(file, []byte(`"payload": "`)) + 40
	for _, x := range []byte("AB") { // whichever differs changes one letter
		bad := bytes.Clone(file)
		if bad[at] == x {
			continue
		}
		bad[at] = x
		if _, err := OpenList(bad, pub, now); err == nil {
			t.Error("a changed list was accepted")
		}
	}
	if _, err := OpenList(file, nil, now); err == nil {
		t.Error("no key, and still accepted")
	}
}

func TestPass(t *testing.T) {
	pub, key, _ := ed25519.GenerateKey(nil)
	_, otherKey, _ := ed25519.GenerateKey(nil)
	now := time.Now()
	p := Pass{ID: "a", Key: "k", Expires: now.Add(time.Hour).Unix()}
	good := SignPass(p, key)
	if q, err := OpenPass(good, pub, now); err != nil || q != p {
		t.Fatal("a good pass was refused", err)
	}
	for name, bad := range map[string]string{"empty": "", "someone else's": SignPass(p, otherKey), "cut": good[:len(good)-4], "no signature": good[:strings.LastIndex(good, ".")+1], "words": "crp1.a.b", "too long": good + strings.Repeat("a", 2000)} {
		if _, err := OpenPass(bad, pub, now); err == nil {
			t.Error(name, "was accepted")
		}
	}
	if _, err := OpenPass(good, pub, now.Add(2*time.Hour)); err == nil {
		t.Error("an expired pass was accepted")
	}
	// a signature made for a list is no good for a pass
	raw, _ := SignList(List{}, key)
	if _, err := OpenPass("crp1."+string(raw), pub, now); err == nil {
		t.Error("a list was accepted as a pass")
	}
}

func FuzzOpenPass(f *testing.F) {
	pub, key, _ := ed25519.GenerateKey(nil)
	good := SignPass(Pass{ID: "a", Key: "k", Expires: 1 << 40}, key)
	f.Add(good)
	f.Fuzz(func(t *testing.T, s string) {
		if _, err := OpenPass(s, pub, time.Now()); err == nil && s != good {
			t.Errorf("accepted %q", s)
		}
	})
}

func TestKeys(t *testing.T) {
	if !ValidKey("yAnz5TF+lXXJte14tji3zlMNq+hd2rYUIgJBgB3fBmk=") {
		t.Error("a key was refused")
	}
	for _, s := range []string{"", "x", "yAnz5TF+lXXJte14tji3zlMNq+hd2rYUIgJBgB3fBml=", "yAnz5TF+lXXJte14tji3zlMNq+hd2rYUIgJBgB3fBmk=\n", "yAnz5TF+lXXJte14tji3zlMNq+hd2rYUIgJBgB3f"} {
		if ValidKey(s) {
			t.Errorf("accepted %q", s)
		}
	}
}
