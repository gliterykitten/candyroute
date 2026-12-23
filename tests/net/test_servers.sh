#!/bin/bash
# The app with three routing servers, one of them false. Needs root and Go.
#   tests/net/test_servers.sh <build dir> [folder for pictures]
BUILD=$(cd "${1:-build}" && pwd)
source "$(dirname "$0")/world.sh"
source "$(dirname "$0")/servers.sh"
state() { in_ns cr-pc sh -c 'ip rule; ip route show table all; ip -br link | sort; nft list ruleset; cat /proc/sys/net/ipv4/conf/*/rp_filter'; }
trap 'kill $HANDS 2>/dev/null; servers_down; world_down; rm -rf "$WORLD"' EXIT
world_up; servers_up
result=0
check() { if eval "$2"; then echo "  ok    $1"; else echo "  FAIL  $1"; result=1; fi; }

echo "== strangers"
in_ns cr-pc wireguard-go stranger >/dev/null 2>&1 || in_ns cr-pc ip link add stranger type wireguard
printf '[Interface]\nPrivateKey = %s\n[Peer]\nPublicKey = %s\nEndpoint = 198.51.101.2:51820\nAllowedIPs = 0.0.0.0/0\n' "$(wg genkey)" "$(python3 -I -c 'import json,sys; print(json.load(open(sys.argv[1]))["key"])' "$WORLD/n1/identity.json")" | in_ns cr-pc wg setconf stranger /dev/stdin
ip -n cr-pc addr add 10.87.0.77/32 dev stranger; ip -n cr-pc link set stranger up; ip -n cr-pc route add 10.87.0.1/32 dev stranger
check "a tunnel nobody let in stays shut" '! in_ns cr-pc ping -c 2 -i 0.3 -W 1 10.87.0.1 >/dev/null && ! in_ns cr-pc wg show stranger latest-handshakes | grep -qv "	0$"'
ip -n cr-pc link del stranger
check "only the API answers"              '[ "$(in_ns cr-pc python3 -I -c "
import socket
from concurrent.futures import ThreadPoolExecutor
def t(p):
    s = socket.socket(); s.settimeout(0.7)
    return p if s.connect_ex((\"198.51.101.2\", p)) == 0 else 0
print(*[p for p in ThreadPoolExecutor(200).map(t, range(1, 1025)) if p])")" = 443 ]'

echo "== the app"
state > "$WORLD/before"
# the app asks for things that happen elsewhere by writing a line here
mkfifo "$WORLD/do"
( exec 9>&-; while [ -d "$WORLD" ]; do if read -r -t 1 what <> "$WORLD/do"; then eval "$what" > "$WORLD/said" 2>&1; mv "$WORLD/said" "$WORLD/done"; fi; done ) & HANDS=$!
# the test list is in the test network; a proxy of this computer can't reach it
export no_proxy=lists.candyroute.test NO_PROXY=lists.candyroute.test
export WORLD HERE QT_QPA_PLATFORM=offscreen CANDYROUTE_NETWORK="$WORLD/network.json"
{ cat /etc/hosts; echo "203.0.113.11 dynamodb.eu-central-1.amazonaws.com"; echo "198.51.100.5 lists.candyroute.test"; } > "$WORLD/hosts"
in_ns cr-pc unshare --mount sh -c 'mount --bind "$WORLD/hosts" /etc/hosts && exec "$@"' - "$BUILD/test_ui" servers "$2" || result=1
sleep 0.5; state > "$WORLD/after"
check "the network is as it was before"   'diff "$WORLD/before" "$WORLD/after"'
check "no server wrote down who came"     '! grep -rE "192\.0\.2|10\.87\." "$WORLD"/n?.log'
[ $result = 0 ] || tail -n 4 "$WORLD"/n?.log
exit $result
