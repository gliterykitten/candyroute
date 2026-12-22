# How CandyRoute works

| Part | Where | What it does |
| --- | --- | --- |
| Engine | `src/core` | Measures routes, traces them, decides. No Qt, no root. |
| Helper | `src/helper` | The only part that runs as root. Sets routes up and takes them away. |
| App | `src/app` | Games, settings, looks, and the optimizing itself. |
| Interface | `qml` | Sidebar, pages, controls. Every look value comes from a token in `src/app/look.cpp`. |
| Benchmark | `src/cli` | `candyroute-bench`, the same measurements in a terminal. |

## Routes

- **Direct**: your normal connection. Always there, always measured.
- **Other connections**: a second cable, Wi-Fi or phone, if the computer has one.
- **Relays**: WireGuard servers you add.

All routes are probed at the same moment, with ICMP or a TCP handshake. A TCP attempt without an answer after 0.95 s counts as lost: after 1 s Linux silently sends it again, and a lost packet would look like a ping of 1000 ms.

## What is measured

1. An address you set in the game's profile.
2. Otherwise the server the game talks to, once CandyRoute has seen its packets.
3. If that server ignores probes: the last router before it that answers.
4. Until then: a data centre in the region you chose. The app always names which of these it is.

## Deciding

Cost of a route = median ping + 2 × jitter + 6 × percent lost. Another route has to be better by 5 ms and 8 % (both adjustable). While you play it also has to stay better for 15 s, with 60 s between switches. One lost packet never decides. A route that is silent for 4 s is left at once.

## Moving one game only

The helper puts the game's processes in a cgroup. An nftables rule marks what that cgroup sends, and a routing rule sends marked packets to the chosen route's table. Other programs are never marked.

A connection belongs to the route it was opened on. A new choice therefore applies from the next match. Only when a route dies are open connections moved, because they would be lost anyway.

IPv6 is not rerouted.

## Undoing it

The helper keeps a journal in `/run`. It removes everything when it is told to quit, when the app disappears, when it is ended by a signal, and, after a crash, the next time it starts. By hand: `sudo /usr/lib/candyroute/candyroute-helper --clean`.

The helper accepts a fixed set of commands, checks every value, runs programs without a shell, and never prints a key.

## Files

- `~/.config/candyroute`: settings, relays (readable only by you), look, themes
- `~/.local/share/candyroute`: sessions, log, background picture
