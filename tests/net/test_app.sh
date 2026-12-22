#!/bin/bash
# The whole app in the test network. Needs root.
#   tests/net/test_app.sh <build dir> [folder for pictures]
BUILD=$(cd "${1:-build}" && pwd)
source "$(dirname "$0")/world.sh"
state() { in_ns cr-pc sh -c 'ip rule; ip route show table all; ip -br link | sort; nft list ruleset; cat /proc/sys/net/ipv4/conf/*/rp_filter'; }
trap 'world_down; rm -rf "$WORLD"' EXIT
world_up
state > "$WORLD/before"
export WORLD HERE QT_QPA_PLATFORM=offscreen
{ cat /etc/hosts; echo "203.0.113.11 dynamodb.eu-central-1.amazonaws.com"; } > "$WORLD/hosts"
in_ns cr-pc unshare --mount sh -c 'mount --bind "$WORLD/hosts" /etc/hosts && exec "$@"' - "$BUILD/test_ui" network "$2"; result=$?
sleep 0.5; state > "$WORLD/after"
if diff "$WORLD/before" "$WORLD/after"; then echo "  ok    the network is as it was before"; else echo "  FAIL  something was left behind"; result=1; fi
exit $result
