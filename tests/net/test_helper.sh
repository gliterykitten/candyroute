#!/bin/bash
# End-to-end test of candyroute-helper on real packets. Needs root.
#   tests/net/test_helper.sh <build dir>
BUILD=$(cd "${1:-build}" && pwd)
source "$(dirname "$0")/world.sh"
fails=0
check() { if eval "$2"; then echo "  ok    $1"; else echo "  FAIL  $1"; fails=$((fails+1)); fi; }
state() { in_ns cr-pc sh -c 'ip rule; ip route show table all; ip -br link | sort; nft list ruleset; cat /proc/sys/net/ipv4/conf/*/rp_filter'; ls -d "$CG"/candyroute 2>/dev/null; }
CG=$(awk '$3=="cgroup2"{print $2; exit}' /proc/mounts)
trap 'exec 3>&-; exec 5>&-; kill $GAME 2>/dev/null; world_down; rm -rf "$WORLD"' EXIT
world_up
state > "$WORLD/before"

start_helper() {
  rm -f "$WORLD/in"; mkfifo "$WORLD/in"; : > "$WORLD/out"
  exec_ns cr-pc "$BUILD/candyroute-helper" < "$WORLD/in" >> "$WORLD/out" 2>&1 3>&- 5>&- & HELPER=$!
  exec 3> "$WORLD/in"
  for _ in $(seq 50); do grep -q "ok start" "$WORLD/out" && break; sleep 0.1; done
}
say() { : > "$WORLD/out"; echo "$*" >&3; for _ in $(seq 80); do grep -qE '^(ok|err) ' "$WORLD/out" && break; sleep 0.1; done; cat "$WORLD/out" | grep -v '^\[' ; }
last() { sleep "${1:-1.6}"; tail -n1 "$WORLD/game"; }

mkfifo "$WORLD/gin"
exec_ns cr-pc setpriv --reuid 65534 --clear-groups python3 "$HERE/game.py" client < "$WORLD/gin" > "$WORLD/game" 2> "$WORLD/refused" 3>&- & GAME=$!
exec 5> "$WORLD/gin"
key() { awk -F' = ' -v k="$1" '$1==k{print $2}' "$WORLD/relay.conf"; }
WG="wg 1 $(key PrivateKey) 10.77.0.2 $(key PublicKey) - 198.51.100.5 51820 25 0"

echo "== a game on another route"
start_helper
check "tunnel comes up"                  '[ "$(say $WG)" = "ok wg 1" ]'
check "game is adopted"                  '[ "$(say game $GAME)" = "ok game $GAME" ]'
check "game starts on the normal route"  'last | grep -q "192.0.2.2="'
check "a route is verified, not assumed"  'in_ns cr-pc ping -c 2 -i 0.3 -W 1 -I candyroute1 10.77.0.1 >/dev/null; [ "$(say verify 1)" = "ok verify 1" ]'
check "one that isn't there is not"       'say verify 2 | grep -q "^err verify 2 it is not set up"'
check "few root powers are left"          '[ "$(awk "/^CapEff/{print \$2}" /proc/$HELPER/status)" = "$(printf %016x $((1<<12 | 1<<13 | 1<<1 | 1<<19)))" ] && grep -q "NoNewPrivs:.1" /proc/$HELPER/status'
check "route 1 accepted"                 '[ "$(say route 1)" = "ok route 1" ]'
check "an open match is not interrupted" 'l=$(last); echo "$l" | grep -q "192.0.2.2=" && ! echo "$l" | grep -q "10.9.0.1"'
check "though it is recognised"          'say flows | grep -qE "^flow 203.0.113.10 udp 27015 0 [0-9]+"'
check "and can be moved"                 '[ "$(say move 1)" = "ok move 1" ] && last | grep -q "10.9.0.1=" && say move 0 | grep -q ok && last | grep -q "192.0.2.2="; say route 1 >/dev/null'
echo new >&5
check "the next match uses the relay"    'l=$(last); echo "$l" | grep -q "10.9.0.1=" && ! echo "$l" | grep -q "192.0.2.2"'
# noticed after its first packets, before the first answer (a second away here)
cable 500 0 0; sleep 0.3
exec_ns cr-pc setpriv --reuid 65534 --clear-groups python3 "$HERE/game.py" client < /dev/null > "$WORLD/early" 2>&1 3>&- 5>&- & EARLY=$!
for _ in $(seq 40); do in_ns cr-pc ss -Huanp | grep -q "pid=$EARLY," && break; sleep 0.05; done; sleep 0.2; say game $EARLY >/dev/null
check "a game noticed a moment late isn't cut off" 'sleep 3; tail -n1 "$WORLD/early" | grep -qE "^(192.0.2.2|10.9.0.1)="'
kill $EARLY; cable 30 6 1; sleep 1.2
exec_ns cr-game python3 -c "
import socket; s=socket.create_server((\"203.0.113.10\",7001)); c,who=s.accept()
while True: c.sendall(who[0].encode()) if c.recv(9) else exit()" & 
sleep 0.5; exec_ns cr-pc setpriv --reuid 65534 --clear-groups python3 -u -c "
import os,socket,time,sys,runpy; c=socket.create_connection((\"203.0.113.10\",7001)); c.settimeout(3)
import threading
def login():
    while True: time.sleep(0.3); c.sendall(b\"x\"); os.write(7, c.recv(99)+b\"\\n\")
threading.Thread(target=login,daemon=True).start()
sys.argv=[\"game.py\",\"client\"]; runpy.run_path(\"$HERE/game.py\")" < /dev/null > "$WORLD/early" 2> "$WORLD/refused2" 7> "$WORLD/login" 3>&- 5>&- & EARLY=$!
for _ in $(seq 40); do [ -s "$WORLD/early" ] && break; sleep 0.1; done; say game $EARLY >/dev/null
check "its first packets take the relay too"       '[ "$(say fresh 1)" = "ok fresh 1" ] && sleep 1.2 && tail -n1 "$WORLD/early" | grep -qE "^10.9.0.1=[0-9]+$"'
check "and none of its packets was refused"        '! grep -q refused "$WORLD/refused2"'
n=$(wc -l < "$WORLD/login"); for _ in $(seq 50); do [ "$(wc -l < "$WORLD/login")" -gt "$n" ] && break; sleep 0.1; done
check "a login it has begun goes on where it was"  '[ "$(wc -l < "$WORLD/login")" -gt "$n" ] && [ "$(sort -u "$WORLD/login")" = 192.0.2.2 ]'
kill $EARLY
check "other programs stay direct"       '[ "$(in_ns cr-pc python3 -c "
import socket; s=socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.settimeout(1)
for i in range(9):
    s.sendto(b\"x\",(\"203.0.113.10\",27015))
    try: print(s.recv(99).decode()); break
    except OSError: pass")" = "192.0.2.2" ]'
check "the game server is discovered"    'say flows | grep -qE "^flow 203.0.113.10 udp 27015 1 [0-9]+"'
in_ns cr-pc "$BUILD/candyroute-bench" 203.0.113.10 --via candyroute1 --seconds 6 --rate 10 | tee "$WORLD/bench" | sed 's/^/        /'
check "its answers are counted"           'say flows | grep -qE "^back 203.0.113.10 udp 27015 1 [1-9]"'
check "the relay measures faster"        'awk "/^direct/{d=\$2} /^candyroute1/{r=\$2} END{exit !(d>55 && r>0 && r<20)}" "$WORLD/bench"'
echo "== failover"
check "move back also moves open matches" '[ "$(say move 0)" = "ok move 0" ] && last | grep -q "192.0.2.2="'
check "and to the relay again"           '[ "$(say move 1)" = "ok move 1" ] && last | grep -q "10.9.0.1="'
check "losing the tunnel falls back"     'say drop 1 >/dev/null; echo new >&5; last | grep -q "192.0.2.2="'
echo "== whoever runs the other end"
say $WG >/dev/null; say route 1 >/dev/null; in_ns cr-pc ping -c 1 -W 2 -I candyroute1 10.77.0.1 >/dev/null
# replies would find no way back in any case, so what counts is whether a packet arrives
hears() { exec_ns "$1" python3 -I -u -c '
import socket
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.bind(("0.0.0.0", 7777))
while True: print(s.recv(99).decode())' > "$WORLD/heard-$1" 3>&- 5>&- & echo $! >> "$WORLD/pids"; }
hears cr-pc; hears cr-isp; sleep 0.5
arrives() { local m=$RANDOM$RANDOM; in_ns "$1" bash -c "for i in 1 2 3; do echo -n $m > /dev/udp/$3/7777; sleep 0.1; done"; sleep 0.2; grep -q $m "$WORLD/heard-$2"; }
ip -n cr-relay route add 192.0.2.1/32 dev crrelay
in_ns cr-relay wg set crrelay peer "$(echo "$PC_KEY" | wg pubkey)" allowed-ips 10.77.0.2/32,192.0.2.1/32
check "a program here listens"           'arrives cr-isp cr-pc 192.0.2.2'
check "a relay can't send to it"         '! arrives cr-relay cr-pc 10.77.0.2'
check "nor into the network behind"      '! arrives cr-relay cr-isp 192.0.2.1'
in_ns cr-pc nft flush chain inet candyroute through; in_ns cr-pc nft flush chain inet candyroute guard
check "(without the guard it could)"     'arrives cr-relay cr-pc 10.77.0.2 && arrives cr-relay cr-isp 192.0.2.1'
ip -n cr-relay route del 192.0.2.1/32
echo "== name lookups"
answer() { exec_ns "$1" python3 -I -c '
import socket, sys
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.bind((sys.argv[1], 53))
while True:
    _, who = s.recvfrom(512); s.sendto((sys.argv[2] or who[0]).encode(), who)' "$2" "$3" 3>&- 5>&- & echo $! >> "$WORLD/pids"; }
answer cr-game 203.0.113.10 ""; answer cr-pc 127.0.0.53 local; answer cr-isp 192.0.2.1 router
ASK='
import socket, sys
for line in sys.stdin:
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.settimeout(1)
    for i in range(4):
        s.sendto(b"q", (line.strip(), 53))
        try: print(s.recv(99).decode(), flush=True); break
        except OSError: pass
    else: print("silence", flush=True)'
mkfifo "$WORLD/qin"; exec_ns cr-pc python3 -I -c "$ASK" < "$WORLD/qin" > "$WORLD/q" 2>&1 3>&- 5>&- & Q=$!; echo $Q >> "$WORLD/pids"; exec 6> "$WORLD/qin"; sleep 0.5
look() { local n=$(wc -l < "$WORLD/q"); echo "$1" >&6; for _ in $(seq 50); do [ "$(wc -l < "$WORLD/q")" -gt "$n" ] && break; sleep 0.1; done; tail -n 1 "$WORLD/q"; }
say game $Q >/dev/null
check "the normal DNS, unless asked for"  '[ "$(look 127.0.0.53)" = local ]'
check "a wrong address is refused"        'say dns "9.9.9.9;x" | grep -q "^err dns"'
check "lookups through the route"         '[ "$(say dns 203.0.113.10)" = "ok dns 203.0.113.10" ] && [ "$(look 127.0.0.53)" = 10.9.0.1 ] && [ "$(look 192.0.2.1)" = 10.9.0.1 ]'
check "other programs keep their DNS"     '[ "$(echo 127.0.0.53 | in_ns cr-pc python3 -I -c "$ASK")" = local ]'
check "on the normal route, normal DNS"   'say route 0 >/dev/null; [ "$(look 127.0.0.53)" = local ]'
exec 6>&-; say dns - >/dev/null; say drop 1 >/dev/null
echo "== strict"
say $WG >/dev/null; say strict on >/dev/null; say route 1 >/dev/null; say move 1 >/dev/null
check "the game goes through the relay"   'last | grep -q "10.9.0.1="'
exec_ns cr-pc setpriv --reuid 65534 --clear-groups python3 -u -c "
import socket,time; s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); s.settimeout(0.05)
def play(n):
    for i in range(n):
        try: s.sendto(b\"x\",(\"203.0.113.10\",27015))
        except OSError: time.sleep(0.05)
        try: print(s.recv(99).decode())
        except OSError: pass
play(8); time.sleep(1)
try:
    while True: print(s.recv(99).decode())          # late answers
except OSError: pass
time.sleep(2); print(\"again\"); play(150)" > "$WORLD/quiet" 3>&- 5>&- & QUIET=$!
sleep 1.5; say game $QUIET >/dev/null; say move 1 >/dev/null; sleep 2.5; say flows >/dev/null; sleep 2
check "a connection that was quiet isn't let around it" 'sed -n "/again/,\$p" "$WORLD/quiet" | grep -q 10.9.0.1 && ! sed -n "/again/,\$p" "$WORLD/quiet" | grep -q 192.0.2.2 && grep -q 192.0.2.2 "$WORLD/quiet"'
kill $QUIET 2>/dev/null
ip -n cr-pc link del candyroute1
check "without it, nothing leaks"         'last 2.2 | grep -q silence'
check "and that is noticed"               'say verify 1 | grep -q "^err verify 1 its network device is gone"'
say strict off >/dev/null; say move 0 >/dev/null; : > "$WORLD/refused"
check "until it may again"                'last | grep -q "192.0.2.2="'
say $WG >/dev/null; say route 1 >/dev/null; in_ns cr-relay wg set crrelay peer "$(echo "$PC_KEY" | wg pubkey)" remove
check "a relay that shut us out isn't verified" 'say drop 1 >/dev/null; say $WG >/dev/null; in_ns cr-pc ping -c 1 -W 1 -I candyroute1 10.77.0.1 >/dev/null; say verify 1 | grep -q "has not answered yet"'
in_ns cr-relay wg set crrelay peer "$(echo "$PC_KEY" | wg pubkey)" allowed-ips 10.77.0.2/32
echo "== another game"
check "reset"                             '[ "$(say reset)" = "ok reset" ]'; state > "$WORLD/after"
check "leaves nothing"                    'diff "$WORLD/before" "$WORLD/after"'
check "and it works again"                '[ "$(say $WG)" = "ok wg 1" ] && [ "$(say game $GAME)" = "ok game $GAME" ] && [ "$(say route 1)" = "ok route 1" ]; echo new >&5; last | grep -q "10.9.0.1="'
echo "== refusals"
check "bad key refused"                  'say wg 2 nope 10.0.0.1 x - 1.1.1.1 1 1 0 | grep -q "^err wg 2 bad tunnel"'
check "unknown route refused"            'say route 7 | grep -q "^err route"'
check "shell characters are just text"   'say uplink 3 "eth0;touch" - | grep -q "^err uplink 3 no such"'
check "a key is never echoed"            '! say $WG | grep -q "$(key PrivateKey)"'
echo "== restoration"
say route 1 >/dev/null; exec 3>&-; wait $HELPER; state > "$WORLD/after"
check "normal exit leaves no trace"      'diff "$WORLD/before" "$WORLD/after"'
check "the game keeps running"           'kill -0 $GAME && last 2.2 | grep -q "192.0.2.2="'
check "no packet was ever refused"       '! grep . "$WORLD/refused"'
start_helper; say $WG >/dev/null; say game $GAME >/dev/null; say route 1 >/dev/null
kill -9 $HELPER; wait $HELPER 2>/dev/null; exec 3>&-
check "a killed helper leaves things"    '! state | diff -q "$WORLD/before" - >/dev/null'
in_ns cr-pc "$BUILD/candyroute-helper" --clean; state > "$WORLD/after"
check "the next start cleans them up"    'diff "$WORLD/before" "$WORLD/after"'
[ $fails = 0 ] && echo "all passed" || { echo "$fails failed"; exit 1; }
