#!/bin/bash
# Runs relay/setup-relay.sh on a "server" like the ones of big clouds: a
# private address behind the provider's, and a firewall that refuses all but
# SSH. Then two computers use it. Needs root; nothing outside is touched.
root=$(cd "$(dirname "$0")/../.." && pwd); W=$(mktemp -d); bad=0
exec 9> /run/lock/candyroute-test; flock -w 120 9 || exit 1
ok() { if eval "$2"; then echo "  ok    $1"; else echo "  FAIL  $1"; bad=1; fi; }
n() { local x=$1; shift; ip netns exec "$x" "$@"; }
end() { for x in cr-pc cr-isp cr-srv; do ip netns del $x 2>/dev/null; done; rm -r "$W"; }; trap end EXIT
for x in cr-pc cr-isp cr-srv; do ip netns del $x 2>/dev/null; ip netns add $x; ip -n $x link set lo up; done
ip link add pc netns cr-isp type veth peer name eth0 netns cr-pc; ip link add srv netns cr-isp type veth peer name eth0 netns cr-srv
ip -n cr-pc addr add 192.0.2.2/24 dev eth0; ip -n cr-srv addr add 10.0.0.5/24 dev eth0
ip -n cr-isp addr add 192.0.2.1/24 dev pc; ip -n cr-isp addr add 10.0.0.1/24 dev srv; ip -n cr-isp addr add 203.0.113.10/32 dev lo
for x in "cr-pc eth0" "cr-srv eth0" "cr-isp pc" "cr-isp srv"; do set -- $x; ip -n $1 link set $2 up; n $1 ethtool -K $2 tx off >/dev/null 2>&1; done
ip -n cr-pc route add default via 192.0.2.1; ip -n cr-srv route add default via 10.0.0.1; n cr-isp sysctl -qw net.ipv4.ip_forward=1
n cr-isp nft -f - <<< 'table ip t { chain a { type nat hook prerouting priority -100; ip daddr 198.51.100.5 dnat to 10.0.0.5; }; chain b { type nat hook postrouting priority 100; ip saddr 10.0.0.5 oifname "pc" snat to 198.51.100.5; }; }'
n cr-srv iptables-restore <<< $'*filter\n:INPUT ACCEPT\n:FORWARD ACCEPT\n:OUTPUT ACCEPT\n-A INPUT -m state --state RELATED,ESTABLISHED -j ACCEPT\n-A INPUT -p tcp --dport 22 -j ACCEPT\n-A INPUT -j REJECT\n-A FORWARD -j REJECT\nCOMMIT'
n cr-srv iptables -S > "$W/before"
mkdir "$W/bin" "$W/wg" "$W/sysctl"      # no systemd in there: its part is played by wg-quick itself
printf '#!/bin/sh\ncase $1 in restart) setsid -w wg-quick down candyrelay; setsid -w wg-quick up candyrelay;; disable) setsid -w wg-quick down candyrelay;; esac\n' > "$W/bin/systemctl"; chmod +x "$W/bin/systemctl"
setup() { n cr-srv unshare -m sh -c 'mount --bind "$1/wg" /etc/wireguard; mount --bind "$1/sysctl" /etc/sysctl.d; PATH="$1/bin:$PATH"; shift; exec "$@"' x "$W" "$@"; }
mkdir -p /etc/wireguard
echo 198.51.100.5 | setup script -qec "bash $root/relay/setup-relay.sh" /dev/null > "$W/one" 2>"$W/err"
ok "it asks for the public address and uses it" 'grep -q "^Endpoint = 198.51.100.5:51820" "$W/one"'
setup setsid bash "$root/relay/setup-relay.sh" > "$W/two" 2>>"$W/err"
ok "without anyone to ask, it says what to fill in" 'grep -q "^Endpoint = PUT-THE-PUBLIC-ADDRESS-HERE:51820" "$W/two"'
sed -i 's/PUT-THE-PUBLIC-ADDRESS-HERE/198.51.100.5/' "$W/two"
use() { tr -d '\r' < "$W/$1" | sed -n '/^\[Interface\]/,$p' > "$W/crt.conf"; n cr-pc wg-quick up "$W/crt.conf" >/dev/null 2>&1; n cr-pc ping -c 3 -i 0.3 -W 2 203.0.113.10 >/dev/null; local r=$?; from=$(n cr-pc wg show crt latest-handshakes | awk '{print $2}'); n cr-pc wg-quick down "$W/crt.conf" >/dev/null 2>&1; [ $r = 0 ] && [ "${from:-0}" -gt 0 ]; }
ok "the first computer reaches the internet through it" 'use one'
ok "so does the second" 'use two'
ok "the first still does" 'use one'
setup bash "$root/relay/setup-relay.sh" --remove > /dev/null 2>&1
ok "--remove leaves the firewall as it was" 'n cr-srv iptables -S | diff - "$W/before"'
ok "and no relay" '! n cr-srv ip link show candyrelay >/dev/null 2>&1 && [ -z "$(ls "$W/wg" "$W/sysctl" | grep candyrelay)" ]'
[ $bad = 0 ] && echo "relay: all passed" || { cat "$W/err"; cat "$W/one"; exit 1; }
