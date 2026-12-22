# A small internet out of network namespaces. Sourced by the network tests.
#
#   cr-pc 192.0.2.2 ── cr-isp ──(slow cable, delay.py)── cr-game 203.0.113.10
#                        └── cr-relay 198.51.100.5 ──────── cr-game (short cable)
#
# The normal path to the game server is long and unsteady, the path through
# the relay is short: exactly the case a relay is for. Real packets, real
# WireGuard, nothing is mocked.
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
WORLD=${WORLD:-$(mktemp -d)}
in_ns() { local n=$1; shift; nsenter --net=/run/netns/"$n" "$@"; }

exec_ns() { local n=$1; shift; exec 9>&-; exec nsenter --net=/run/netns/"$n" "$@"; }   # for "&": $! is then the program itself

world_down() {
  [ -f "$WORLD/pids" ] && kill $(cat "$WORLD/pids") 2>/dev/null
  for n in cr-pc cr-isp cr-cable cr-relay cr-game; do ip netns del $n 2>/dev/null; done
  rm -f "$WORLD/pids"
}

link() { ip link add name "$2" netns "$1" type veth peer name "$4" netns "$3"; ip -n "$1" link set dev "$2" up; ip -n "$3" link set dev "$4" up; }

world_up() {
  exec 9> /run/lock/candyroute-test; flock -w 120 9 || exit 1      # one test network at a time
  world_down
  for n in cr-pc cr-isp cr-cable cr-relay cr-game; do
    ip netns add $n; ip -n $n link set lo up
    in_ns $n sysctl -qw net.ipv4.ping_group_range="0 2147483647" net.ipv4.ip_forward=1
  done
  link cr-pc eth0 cr-isp pc; link cr-relay eth0 cr-isp relay; link cr-isp cable cr-cable a; link cr-cable b cr-game eth0; link cr-relay eth1 cr-game eth1
  ip -n cr-pc addr add 192.0.2.2/24 dev eth0;       ip -n cr-pc route add default via 192.0.2.1
  ip -n cr-isp addr add 192.0.2.1/24 dev pc;        ip -n cr-isp addr add 198.51.100.1/24 dev relay; ip -n cr-isp addr add 203.0.113.1/24 dev cable
  ip -n cr-relay addr add 198.51.100.5/24 dev eth0; ip -n cr-relay route add default via 198.51.100.1; ip -n cr-relay addr add 10.9.0.1/24 dev eth1
  ip -n cr-game addr add 203.0.113.10/24 dev eth0;  ip -n cr-game route add default via 203.0.113.1;   ip -n cr-game addr add 10.9.0.2/24 dev eth1
  ip -n cr-game addr add 203.0.113.11/24 dev eth0    # the reference city: reached the same slow way over the relay
  ip -n cr-relay route add 203.0.113.10/32 via 10.9.0.2 dev eth1
  # veth leaves checksums to the "hardware"; the cable forwards raw frames
  for x in "cr-pc eth0" "cr-isp cable" "cr-isp pc" "cr-isp relay" "cr-game eth0" "cr-relay eth0"; do set -- $x; in_ns $1 ethtool -K $2 tx off >/dev/null 2>&1; done
  cable 30 6 1
  exec_ns cr-cable python3 "$HERE/delay.py" a b "$WORLD/cable" & echo $! >> "$WORLD/pids"

  RELAY_KEY=$(wg genkey); PC_KEY=$(wg genkey)
  if ! in_ns cr-relay ip link add crrelay type wireguard 2>/dev/null; then
    exec_ns cr-relay wireguard-go -f crrelay >/dev/null 2>&1 & echo $! >> "$WORLD/pids"
    for _ in $(seq 50); do in_ns cr-relay wg show crrelay >/dev/null 2>&1 && break; sleep 0.1; done
  fi
  printf '[Interface]\nPrivateKey = %s\nListenPort = 51820\n[Peer]\nPublicKey = %s\nAllowedIPs = 10.77.0.2/32\n' "$RELAY_KEY" "$(echo "$PC_KEY" | wg pubkey)" | in_ns cr-relay wg setconf crrelay /dev/stdin
  ip -n cr-relay addr add 10.77.0.1/24 dev crrelay; ip -n cr-relay link set crrelay up
  in_ns cr-relay nft -f - <<< 'table ip t { chain p { type nat hook postrouting priority 100; ip saddr 10.77.0.0/24 oifname != "crrelay" masquerade; }; }'
  printf '[Interface]\nPrivateKey = %s\nAddress = 10.77.0.2/32\n[Peer]\nPublicKey = %s\nEndpoint = 198.51.100.5:51820\nAllowedIPs = 0.0.0.0/0\nPersistentKeepalive = 25\n' "$PC_KEY" "$(echo "$RELAY_KEY" | wg pubkey)" > "$WORLD/relay.conf"

  exec_ns cr-game python3 "$HERE/game.py" server & echo $! >> "$WORLD/pids"
  sleep 0.5
}
cable() { echo "$1 $2 $3" > "$WORLD/cable"; }     # delay ms (one way), jitter ms, loss %
