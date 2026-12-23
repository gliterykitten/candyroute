# Running CandyRoute's servers

This is for whoever runs the servers. There are none yet: the app shows a server only after you have set it up, it has passed every test, and you have signed the list that names it.

## What you need

- Linux, Go 1.24 or newer and `ssh` on your own computer.
- One server per place, with Debian 12 or newer or Ubuntu 22.04 or newer, freshly installed and used for nothing else. It needs a public IPv4 address and your SSH key. One processor core and 1 GB of memory are enough to begin.
- A provider you trust: a real company with its own support, its data centre in the city you name, protection against attacks, two-step login for your account, and terms that allow a VPN server. Check the traffic allowance.

The countries CandyRoute starts with:

| Country | Code | City |
| --- | --- | --- |
| Germany | DE | Frankfurt |
| Netherlands | NL | Amsterdam |
| France | FR | Paris |
| United Kingdom | GB | London |
| Poland | PL | Warsaw |

You are responsible for these servers and for what passes through them. Learn your countries' rules for such a service, and write down who answers complaints, before you let other people in.

## Once: your signing keys

```bash
server/build.sh
```
```bash
build-server/candyroute-admin init --app .
```

Choose a long passphrase. Copy `~/.config/candyroute-admin/keys.json` to a safe place that isn't online. Whoever has this file and the passphrase can send every player to servers of their own. Without the file, nobody can sign lists that existing apps accept.

`init` writes the public key into `data/network.json`. Commit that file and build CandyRoute again. From then on the app looks for the list.

## Add a server

```bash
build-server/candyroute-admin add de-fra-1 --country DE --provider "Your provider" --ssh root@203.0.113.5
```

This copies the program over, sets the server up and tests it. If the new firewall or SSH settings shut you out, the server undoes them after three minutes. If you always connect from the same address, add `--ssh-from 198.51.100.7/32`: SSH then answers nobody else.

Your provider's own firewall must allow UDP 51820, TCP 443, your SSH port, and ping.

For any other place, also give its name and position:

```bash
build-server/candyroute-admin add cz-prg-1 --country CZ --name Czechia --city Prague --at 50.08,14.44 --provider "Your provider" --ssh root@203.0.113.6
```

## Publish

```bash
build-server/candyroute-admin publish --contact "where people can ask for a pass"
```

Every server is tested again. Only those that pass are signed into `network/servers.json`. Commit and push that file: apps download it from there. It is good for 30 days, so publish again at least once a month.

## Let people in

They copy their device key under **Servers** in the app and send it to you.

```bash
build-server/candyroute-admin pass THEIR-DEVICE-KEY --days 90
```

Send them the line it prints. It works for that one device. To take it back, use the id shown with it:

```bash
build-server/candyroute-admin revoke 72ca929f6298
```

You can let everyone in without a pass (`init --open`). Then anyone can use your servers' bandwidth and addresses, for anything. Only do that if you can handle abuse reports.

## Keep an eye on them

```bash
build-server/candyroute-admin watch
```

It asks every server once a minute and prints what changes. `check` runs all tests again. On a server, `candyroute-node status` shows numbers, and `journalctl -u candyroute-node` shows an hourly summary with a warning when unusually many requests were refused.

To update a server's program, run `add` again with the same id. Its keys stay.

## The tests a server must pass

| From outside | From inside |
| --- | --- |
| Answers over TLS 1.3, with its own certificate | SSH accepts only keys |
| Refuses older TLS | The firewall refuses by default, and nothing else listens |
| Refuses devices without a pass, and forged passes | Its keys are private, and the service runs without root |
| No other TCP port is open, from 1 to 1024 and the usual high ones | Security updates install themselves, and none is waiting |
| SSH offers nothing but key logins | Logs are deleted after a week, and the clock is right |
| | Real packets pass through the tunnel |
| | A device can't reach the provider's inner network, the server's own SSH, or mail servers |
| | Its distance to known data centres fits the city |

## Before the first players

- [ ] Every server passes `check`.
- [ ] `govulncheck ./...` in `server/` finds nothing. The servers use only Go's standard library, so keeping Go current matters.
- [ ] Someone other than you has reviewed `server/`. The tests here are the author's own.
- [ ] `keys.json` is backed up offline.
- [ ] You have played over each server yourself.
- [ ] You know what to do if a server is broken into: `remove` it, `publish`, delete the machine, and set up a new one under a new id.
