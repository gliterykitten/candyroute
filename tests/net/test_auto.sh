#!/bin/bash
# Automatic routing in the test network: a game is picked, its route is ready, then
# the game is started by its own launcher. Needs root; with Wine and MinGW it also
# plays a Windows game.
#   tests/net/test_auto.sh <build dir> [folder for pictures]
BUILD=$(cd "${1:-build}" && pwd)
source "$(dirname "$0")/world.sh"
state() { in_ns cr-pc sh -c 'ip rule; ip route show table all; ip -br link | sort; nft list ruleset; cat /proc/sys/net/ipv4/conf/*/rp_filter'; }
trap '[ -n "$WINEPREFIX" ] && timeout 5 wineserver -k; pkill -f "$HERE/launch.py"; pkill -f "$HERE/game.py.*client"; world_down; rm -rf "$WORLD"' EXIT
world_up
state > "$WORLD/before"
export WORLD HERE QT_QPA_PLATFORM=offscreen
{ cat /etc/hosts; echo "203.0.113.11 dynamodb.eu-central-1.amazonaws.com"; } > "$WORLD/hosts"
if command -v wine >/dev/null && command -v x86_64-w64-mingw32-gcc >/dev/null; then
  mkdir -p "$WORLD/Windows Arena" "/run/user/$(id -u)"                       # wineserver wants the second one
  export WINEPREFIX="$WORLD/pfx" WINE_GAME="$WORLD/Windows Arena/arena.exe"
  x86_64-w64-mingw32-gcc "$HERE/game.c" -o "$WINE_GAME" -lws2_32
  WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" timeout 60 wine wineboot -i >/dev/null 2>&1; timeout 10 wineserver -w
else echo "  skip  no Wine or MinGW, so no Windows game"; fi
in_ns cr-pc unshare --mount sh -c 'mount --bind "$WORLD/hosts" /etc/hosts && exec "$@"' - "$BUILD/test_ui" auto "$2"; result=$?
sleep 0.5; state > "$WORLD/after"
if diff "$WORLD/before" "$WORLD/after"; then echo "  ok    the network is as it was before"; else echo "  FAIL  something was left behind"; result=1; fi
exit $result
