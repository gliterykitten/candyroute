# Security

No system is completely secure. This page says what CandyRoute protects against, how that is tested, and what it can't do.

Found a problem? Please report it privately through the Security tab of this repository, not in a public issue.

## What protects you

| Risk | Protection |
| --- | --- |
| Someone sends you to a server of theirs | The server list is signed (Ed25519), and the app holds the public key. Wrong, altered, expired and older lists are refused. |
| Someone answers in a server's place | The list names each server's certificate and tunnel key. Nothing else is accepted, over TLS 1.3 only. A server that fails isn't shown or used. |
| Someone reads or changes traffic on the way to the server | WireGuard encrypts and authenticates every packet. |
| Someone uses your access | A pass works only with your device's secret key, which never leaves your computer. There are no passwords. |
| The other end of a tunnel attacks you | It can answer the game and nothing else. Connections to your computer, or through it, are refused. This also covers relays you add. |
| Another program changes routes | Only the helper can, it asks for an administrator's password, and it only moves your own processes. |
| CandyRoute crashes | Your network is put back when the app ends in any way, and at the latest when it next starts. |

## What protects the servers

SSH by key only. A firewall that refuses by default. Security updates that install themselves. A service without root, in a sandbox. Limits on requests. No way from a player's tunnel to other players, the server itself, or the provider's inner network. Passes that end and can be taken back. [All the tests a server must pass](docs/SERVERS.md#the-tests-a-server-must-pass)

## How it is tested

- `server`: unit tests and fuzzing. `cd server && go test ./...`
- `tests/net/test_servers.sh`: the app with two real servers and an impostor, bad lists, a pass that is taken back, and a server that dies during a match.
- `tests/net/test_auto.sh`: a picked game is started by a stand-in for Steam, Lutris or Proton. All of its processes use the relay, no other program does, and with the strict setting not one packet goes around it.
- `tests/net/test_helper.sh`: routes, the few powers the helper keeps, name lookups, attacks from the other end of a tunnel, and putting the network back.
- The server setup was run on Ubuntu 24.04. Password logins, an open port and readable keys were then introduced on purpose, and each was found.

Nobody outside the project has reviewed it yet.

## What it can't do

- From the server to the game, traffic is as it is without CandyRoute.
- Whoever runs a server could change its software. The signature proves who vouches for a server, not what it does.
- An AppImage and its helper belong to you, so any program you run could change them before you enter your password. The installed package doesn't have this weakness.
- It doesn't protect a computer that is already compromised.
