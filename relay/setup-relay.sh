#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Turns a Linux server of yours into a CandyRoute relay.
#
#   sudo bash setup-relay.sh            set up, or add another computer
#   sudo bash setup-relay.sh --remove   take it all away again
#
# Pick a server close to the game server, or on the way there. This sets up a
# WireGuard interface called "candyrelay" on UDP port 51820, lets it forward
# to the internet, and prints the text to paste into CandyRoute > Routes.
# Your provider's own firewall must allow that UDP port too.
set -euo pipefail
PORT=${PORT:-51820}
DIR=/etc/wireguard
CONF=$DIR/candyrelay.conf

[ "$(id -u)" = 0 ] || { echo "Run this with sudo." >&2; exit 1; }

if [ "${1:-}" = "--remove" ]; then
  systemctl disable --now wg-quick@candyrelay 2>/dev/null || true
  rm -f "$CONF" /etc/sysctl.d/90-candyrelay.conf
  echo "The relay was removed. Packet forwarding stays on until the next restart."
  exit 0
fi

if ! command -v wg-quick >/dev/null || ! command -v nft >/dev/null; then
  if command -v apt-get >/dev/null; then apt-get update -q && apt-get install -y -q wireguard-tools nftables
  elif command -v dnf >/dev/null; then dnf install -y wireguard-tools nftables
  elif command -v pacman >/dev/null; then pacman -S --needed --noconfirm wireguard-tools nftables
  else echo "Install wireguard-tools and nftables first." >&2; exit 1; fi
fi

umask 077
mkdir -p "$DIR"
if [ ! -f "$CONF" ]; then
  # Some providers, Oracle among them, ship servers whose own firewall refuses everything but SSH.
  open="-p udp --dport $PORT -j ACCEPT" out="-i candyrelay -j ACCEPT" back="-o candyrelay -m conntrack --ctstate RELATED,ESTABLISHED -j ACCEPT"
  rules=; command -v iptables >/dev/null && rules="
PostUp = iptables -I INPUT $open; iptables -I FORWARD $out; iptables -I FORWARD $back
PostDown = iptables -D INPUT $open; iptables -D FORWARD $out; iptables -D FORWARD $back"
  cat > "$CONF" <<EOF
[Interface]
Address = 10.86.0.1/24
ListenPort = $PORT
PrivateKey = $(wg genkey)
PostUp = nft 'add table ip candyrelay; add chain ip candyrelay nat { type nat hook postrouting priority 100; }; add rule ip candyrelay nat ip saddr 10.86.0.0/24 oifname != "candyrelay" masquerade'
PostDown = nft delete table ip candyrelay$rules
EOF
  echo "net.ipv4.ip_forward = 1" > /etc/sysctl.d/90-candyrelay.conf
  sysctl -q -p /etc/sysctl.d/90-candyrelay.conf
fi

n=2
while grep -q "AllowedIPs = 10.86.0.$n/32" "$CONF"; do n=$((n + 1)); done
[ "$n" -lt 255 ] || { echo "This relay is full." >&2; exit 1; }
KEY=$(wg genkey)
printf '\n[Peer]\nPublicKey = %s\nAllowedIPs = 10.86.0.%s/32\n' "$(echo "$KEY" | wg pubkey)" "$n" >> "$CONF"
systemctl enable -q wg-quick@candyrelay
systemctl restart wg-quick@candyrelay

PORT=$(awk -F' = ' '$1 == "ListenPort" { print $2 }' "$CONF")
SERVER_KEY=$(awk -F' = ' '$1 == "PrivateKey" { print $2; exit }' "$CONF" | wg pubkey)
# the address this server uses towards the internet
IP=${IP:-$(ip -4 route get 1.1.1.1 | sed -n 's/.* src \([0-9.]*\).*/\1/p')}
case $IP in 10.*|192.168.*|172.1[6-9].*|172.2[0-9].*|172.3[01].*|100.6[4-9].*|100.[7-9][0-9].*|100.1[01][0-9].*|100.12[0-7].*)
  echo "This server only knows its private address, $IP."
  { read -rp "Its public address (the one you connected to): " IP < /dev/tty; } 2>/dev/null || IP=PUT-THE-PUBLIC-ADDRESS-HERE ;;
esac

cat <<EOF

Paste this into CandyRoute > Routes > Add a relay:

[Interface]
PrivateKey = $KEY
Address = 10.86.0.$n/32

[Peer]
PublicKey = $SERVER_KEY
Endpoint = $IP:$PORT
AllowedIPs = 0.0.0.0/0
PersistentKeepalive = 25
EOF
