#!/usr/bin/env python3
"""Joins two interfaces like a long cable: delay, jitter and loss are read
from a file ("delay_ms jitter_ms loss_percent"), so a test can change them."""
import heapq, random, select, socket, sys, time

a, b, conf = sys.argv[1:4]
socks = []
for dev in (a, b):
    s = socket.socket(socket.AF_PACKET, socket.SOCK_RAW, socket.htons(3))
    s.bind((dev, 0))
    s.setblocking(False)
    socks.append(s)
queue, n, checked, last = [], 0, 0, [0, 0]
delay = jitter = loss = 0.0
while True:
    now = time.monotonic()
    if now - checked > 0.1:
        try:
            delay, jitter, loss = map(float, open(conf).read().split())
        except ValueError:
            pass
        checked = now
    while queue and queue[0][0] <= now:
        _, _, out, data = heapq.heappop(queue)
        try:
            socks[out].send(data)
        except OSError:
            pass
    wait = min(0.1, max(0, queue[0][0] - time.monotonic())) if queue else 0.1
    for s in select.select(socks, [], [], wait)[0]:
        data, addr = s.recvfrom(65535)
        if addr[2] == socket.PACKET_OUTGOING:
            continue
        i = socks.index(s)
        arp = data[12:14] == b"\x08\x06"
        if not arp and random.random() * 100 < loss:
            continue
        at = max(last[i], time.monotonic() + (delay + random.uniform(0, jitter)) / 1000)
        last[i] = at
        n += 1
        heapq.heappush(queue, (at, n, 1 - i, data))
