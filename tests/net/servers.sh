# Three CandyRoute servers for the test network. Sourced after world.sh.
#
#   n1  198.51.101.2  right next to the game server
#   n2  198.51.102.2  a little further away
#   n3  198.51.103.2  an impostor: it runs, but isn't who the signed list says
#
# Every one runs the real candyroute-node with its real firewall.
SERVER=$(cd "$HERE/../../server" && pwd)

servers_build() { (cd "$SERVER" && CGO_ENABLED=0 go build -o "$WORLD/bin/" ./cmd/candyroute-node ./internal/testkit); }

node_start() {   # each has a /run of its own, as on a computer of its own
  exec_ns cr-$1 unshare --mount sh -c '
    mount -t tmpfs x /run; mkdir -p /run/wireguard /run/candyroute-node
    ip link show candynode >/dev/null 2>&1 || ip link add candynode type wireguard 2>/dev/null || wireguard-go candynode >/dev/null 2>&1
    sleep 0.3; "$0/bin/candyroute-node" --config "$0/$1" up && exec "$0/bin/candyroute-node" --config "$0/$1" serve' "$WORLD" $1 > "$WORLD/$1.log" 2>&1 &
  echo $! > "$WORLD/$1.pid"
}
node_stop() { kill "$(cat "$WORLD/$1.pid")"; pkill -F /dev/stdin <<< "$(ip netns pids cr-$1)" 2>/dev/null; ip -n cr-$1 link del candynode 2>/dev/null; true; }

servers_down() { for n in n1 n2 n3; do [ -e /run/netns/cr-$n ] && { ip netns pids cr-$n | xargs -r kill 2>/dev/null; ip netns del cr-$n; }; done; ip netns del cr-c2 2>/dev/null; true; }

servers_up() {
  servers_down
  mkdir -p "$WORLD/bin"; [ -x "$WORLD/bin/candyroute-node" ] || servers_build
  KIT="$WORLD/bin/testkit"
  { read -r LIST_KEY; read -r PASS_KEY; } < <("$KIT" keys "$WORLD")
  # a quick way from the servers to the game, beside the slow cable
  link cr-isp fast cr-game eth2; ip -n cr-isp addr add 10.9.9.1/24 dev fast; ip -n cr-game addr add 10.9.9.2/24 dev eth2
  ip -n cr-isp route add 203.0.113.0/24 via 10.9.9.2 table 7
  in_ns cr-game sysctl -qw net.ipv4.conf.all.rp_filter=0 net.ipv4.conf.eth2.rp_filter=0 net.ipv4.conf.eth0.rp_filter=0
  ip netns add cr-c2; link cr-c2 a cr-isp n2; : > "$WORLD/list"
  local i=0
  for n in n1 n2 n3; do
    i=$((i + 1)); ip netns add cr-$n; ip -n cr-$n link set lo up
    if [ $n = n2 ]; then link cr-$n eth0 cr-c2 b; else link cr-$n eth0 cr-isp $n; fi
    in_ns cr-$n sysctl -qw net.ipv4.ip_forward=1
    ip -n cr-isp addr add 198.51.10$i.1/24 dev $n; ip -n cr-$n addr add 198.51.10$i.2/24 dev eth0; ip -n cr-$n route add default via 198.51.10$i.1
    ip -n cr-isp rule add iif $n lookup 7; ip -n cr-game route add 198.51.10$i.0/24 via 10.9.9.1
    in_ns cr-$n ethtool -K eth0 tx off >/dev/null 2>&1; in_ns cr-isp ethtool -K $n tx off >/dev/null 2>&1
    mkdir -p "$WORLD/$n"
    echo "{\"id\":\"$n\",\"wan\":\"eth0\",\"accessKey\":\"$PASS_KEY\"}" > "$WORLD/$n/config.json"
    "$WORLD/bin/candyroute-node" --config "$WORLD/$n" init > "$WORLD/$n/identity.json"
  done
  in_ns cr-isp ethtool -K fast tx off >/dev/null 2>&1; in_ns cr-game ethtool -K eth2 tx off >/dev/null 2>&1
  echo "4 1 0" > "$WORLD/cable2"; exec_ns cr-c2 python3 "$HERE/delay.py" a b "$WORLD/cable2" & echo $! >> "$WORLD/pids"
  # what the operator would sign; for n3 it names keys that n3 doesn't have
  mkdir -p "$WORLD/other"; sed 's/n1/n3/' "$WORLD/n1/config.json" > "$WORLD/other/config.json"; "$WORLD/bin/candyroute-node" --config "$WORLD/other" init > "$WORLD/other/identity.json"
  python3 -I - "$WORLD" > "$WORLD/servers.jsonl" <<'P'
import json, sys
w = sys.argv[1]
for i, (n, c, name, city) in enumerate([("n1", "DE", "Germany", "Frankfurt"), ("n2", "NL", "Netherlands", "Amsterdam"), ("n3", "PL", "Poland", "Warsaw")], 1):
    s = json.load(open(f"{w}/{'other' if n == 'n3' else n}/identity.json"))
    print(json.dumps(s | {"country": c, "name": name, "city": city, "provider": "Test host", "host": f"198.51.10{i}.2", "checked": "2026-01-01", "evidence": "a test network"}))
P
  mkdir -p "$WORLD/web"
  "$KIT" list "$WORLD" 100 30 < "$WORLD/servers.jsonl" > "$WORLD/web/servers.json"
  openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -nodes -keyout "$WORLD/web.key" -out "$WORLD/web.crt" -days 2 -subj /CN=lists.candyroute.test -addext subjectAltName=DNS:lists.candyroute.test 2>/dev/null
  echo "{\"lists\":[\"https://lists.candyroute.test:8443/servers.json\"],\"key\":\"$LIST_KEY\",\"cert\":\"$(openssl x509 -in "$WORLD/web.crt" -outform der | base64 -w0)\"}" > "$WORLD/network.json"
  exec_ns cr-relay python3 -I -c '
import functools, http.server, ssl, sys
h = http.server.ThreadingHTTPServer(("198.51.100.5", 8443), functools.partial(http.server.SimpleHTTPRequestHandler, directory=sys.argv[1] + "/web"))
c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); c.load_cert_chain(sys.argv[1] + "/web.crt", sys.argv[1] + "/web.key")
h.socket = c.wrap_socket(h.socket, server_side=True); h.serve_forever()' "$WORLD" > "$WORLD/web.log" 2>&1 & echo $! >> "$WORLD/pids"
  for n in n1 n2 n3; do node_start $n; done
  for n in n1 n2 n3; do for _ in $(seq 50); do grep -q "is ready" "$WORLD/$n.log" && break; sleep 0.1; done; done
}
