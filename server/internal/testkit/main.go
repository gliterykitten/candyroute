// SPDX-License-Identifier: GPL-3.0-or-later

// testkit makes signed lists and passes for the network tests, good ones and
// bad ones. Its keys are made anew each time and count nowhere else.
//
//	testkit keys DIR                     make keys, print the public halves
//	testkit list DIR SERIAL DAYS         sign the servers on stdin (JSON lines)
//	testkit pass DIR DEVICE-KEY ID DAYS
package main

import (
	"crypto/ed25519"
	"encoding/base64"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"strconv"
	"time"

	"github.com/gliterykitten/candyroute/server/proto"
)

func key(name string) ed25519.PrivateKey {
	seed, err := os.ReadFile(filepath.Join(os.Args[2], name))
	if err != nil {
		panic(err)
	}
	return ed25519.NewKeyFromSeed(seed)
}

func number(i int) int64 {
	n, err := strconv.ParseInt(os.Args[i], 10, 64)
	if err != nil {
		panic(err)
	}
	return n
}

func main() {
	switch os.Args[1] {
	case "keys":
		for _, name := range []string{"list.key", "pass.key"} {
			pub, k, _ := ed25519.GenerateKey(nil)
			if err := os.WriteFile(filepath.Join(os.Args[2], name), k.Seed(), 0o600); err != nil {
				panic(err)
			}
			fmt.Println(base64.StdEncoding.EncodeToString(pub))
		}
	case "list":
		l := proto.List{V: 1, Serial: number(3), Expires: time.Now().Add(time.Duration(number(4)) * 24 * time.Hour).UTC().Truncate(time.Second), Access: "pass", Contact: "the test"}
		d := json.NewDecoder(os.Stdin)
		for {
			var s proto.Server
			if err := d.Decode(&s); errors.Is(err, io.EOF) {
				break
			} else if err != nil {
				panic(err)
			}
			l.Servers = append(l.Servers, s)
		}
		out, _ := proto.SignList(l, key("list.key"))
		fmt.Println(string(out))
	case "pass":
		fmt.Println(proto.SignPass(proto.Pass{ID: os.Args[4], Key: os.Args[3], Expires: time.Now().Add(time.Duration(number(5)) * 24 * time.Hour).Unix()}, key("pass.key")))
	}
}
