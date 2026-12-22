#!/usr/bin/env python3
"""A stand-in multiplayer game. The server answers every packet with the
address it came from; the client prints "<answers from> <count>" twice a second."""
import socket, sys, time

if sys.argv[1] == "server":
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("203.0.113.10", 27015))
    while True:
        _, who = s.recvfrom(2048)
        s.sendto(who[0].encode(), who)

# client: "wait" opens a new match (socket) each time a line arrives on stdin
def match():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.settimeout(0.02)
    return s
import select
s, seen, t = match(), {}, time.monotonic()
while True:
    try:
        s.sendto(b"x" * 80, ("203.0.113.10", 27015))
    except OSError as e:
        print("refused:", e, file=sys.stderr, flush=True)
    try:
        w = s.recv(2048).decode()
        seen[w] = seen.get(w, 0) + 1
    except OSError:
        pass
    if select.select([sys.stdin], [], [], 0)[0] and sys.stdin.readline():
        s = match()
    if time.monotonic() - t > 0.5:
        print(" ".join(f"{k}={v}" for k, v in seen.items()) or "silence", flush=True)
        seen, t = {}, time.monotonic()
