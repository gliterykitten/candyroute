# How CandyRoute works

| Part | Where | What it does |
| --- | --- | --- |
| Engine | `src/core` | Measures routes, traces them, decides. No Qt, no root. |
| Helper | `src/helper` | The only part that runs as root. Sets routes up and takes them away. |
| App | `src/app` | Games, settings, looks, and the optimizing itself. |
| Interface | `qml` | Sidebar, pages, controls. Every look value comes from a token in `src/app/look.cpp`. |
| Servers | `server` | `candyroute-node` runs on each routing server, `candyroute-admin` sets them up, tests them and signs their list. |
| Benchmark | `src/cli` | `candyroute-bench`, the same measurements in a terminal. |

## Routes

- **Direct**: your normal connection. Always there, always measured.
- **Other connections**: a second cable, Wi-Fi or phone, if the computer has one.
- **CandyRoute's servers**: from the signed list, see below.
- **Relays**: WireGuard servers you add.

All routes are probed at the same moment, with ICMP or a TCP handshake. A TCP attempt without an answer after 0.95 s counts as lost: after 1 s Linux silently sends it again, and a lost packet would look like a ping of 1000 ms.

## What is measured

1. An address you set in the game's profile.
2. Otherwise the server the game talks to, once CandyRoute has seen its packets.
3. If that server ignores probes: the last router before it that answers.
4. Until then: a data centre in the region you chose. The app always names which of these it is.

## Deciding

Cost of a route = median ping + 2 × jitter + 6 × percent lost. Another route has to be better by 5 ms and 8 % (both adjustable). While you play it also has to stay better for 15 s, with 60 s between switches. One lost packet never decides. A route that is silent for 4 s is left at once.

## From picking a game to playing it

`src/app/phases.cpp` works out the state that the app shows, from what was measured and confirmed:

1. Picking a game asks the servers in the chosen region for ping, jitter, loss and load, then brings up the best five and your relays, and compares them.
2. The helper then checks the chosen route: the relay has answered in the last 200 seconds, the game's rules are in place, and the kernel would send a packet of the game into it. Together with an answer through that relay within the last 5 seconds, that is **Route Ready**. The check is repeated every 8 seconds, and without it the state is **Reconnecting**.
3. The app notices every new process within 0.1 seconds and checks whether it is the game, because a connection stays on the route it was opened on.
4. **Game Traffic Optimized** needs answers to the game, counted as they come back through the relay, and no busy connection of it on another route in the last 12 seconds.

Without internet it tries again every 6 seconds. A crashed helper is started once more. Changing games resets the helper instead of ending it, so the password isn't needed twice.

## Finding the game

`src/app/library.cpp` and `src/core/system.cpp`. A process belongs to a game if one of these fits: `SteamAppId`, or `AppId=` on Steam's own wrapper; `HEROIC_APP_NAME`; the title Lutris gives; the game's folder; the program you named. If Steam says it is another game, it is another game.

Then the whole family is added: what those processes started, what carries the same launcher marks, and the `wineserver` of the same prefix. That last one matters: Wine and Proton games don't open their connections themselves, their wineserver does. Steam, Heroic, Lutris and the shops' own launchers are never added.

## Moving one game only

The helper puts the game's processes in a cgroup. An nftables rule marks what that cgroup sends, and a routing rule sends marked packets to the chosen route's table. Other programs are never marked.

A connection belongs to the route it was opened on. A new choice therefore applies from the next match. Only when a route dies are open connections moved, because they would be lost anyway.

IPv6 is not rerouted.

With *Never let the game around its relay*, the relay's table ends in a dead end, open connections are moved at the start, IPv6 to the internet is refused for the game, and a dead relay is only left for another relay.

## CandyRoute's servers

1. The app downloads the signed list over HTTPS and checks its signature, date and serial number. The key and the address of the list are in `data/network.json`. While that key is empty, there are no servers.
2. It asks every listed server for its health, accepting only the certificate that the list names, and measures the ping to each. A server that hasn't proven itself is never shown.
3. When you pick a game it takes up to five of the servers you allow, best first, and asks each to admit this device's public key. The answer is an address in that server's tunnel.
4. The tunnels are compared like every other route, all the way to the game server. The server with the best ping to you isn't always the best on the way to the game.
5. If the server in use falls silent for 4 seconds, open connections move to the best route left. A server that restarted is asked again and rejoins the comparison.

New places need no new app: they are added to the list. `docs/SERVERS.md` has the steps.

## The other end of a tunnel

The helper refuses every connection that comes out of a tunnel and doesn't answer one from here. With "Through the route" under Privacy, the game's own name lookups go to Quad9 through the tunnel. Lookups that a program leaves to a system service such as systemd-resolved are that service's own, so they keep the normal way.

## In the background

`src/app/background.cpp` speaks the StatusNotifierItem and dbusmenu protocols over D-Bus itself, because Qt looks for a tray only once, when a program starts. At login the bar often comes later, and bars get restarted. The window is hidden only while a tray host is really registered.

Exit, Ctrl+Q, logging out and SIGTERM all take the same way: tell the helper to quit, wait until it has undone everything, end. If that takes more than 12 seconds the app ends anyway, and the helper cleans up when it notices.

A lock file and a socket in `$XDG_RUNTIME_DIR` keep it to one instance. A second start shows the window of the first. `candyroute --tray` starts without a window; if no tray shows up within 30 seconds, the window opens.

`tests/test_tray.sh` tries all of it in Waybar.

## Undoing it

The helper keeps a journal in `/run`. It removes everything when it is told to quit, when the app disappears, when it is ended by a signal, and, after a crash, the next time it starts. By hand: `sudo /usr/lib/candyroute/candyroute-helper --clean`.

From an AppImage, which root can't look into, the app first puts a new copy of the helper in `~/.local/share/candyroute` and starts that one. The `--clean` command above then uses that path.

The helper accepts a fixed set of commands, checks every value, runs programs without a shell, and never prints a key. After its start it keeps four of root's powers: network settings, raw sockets, reading processes and writing its own files. Neither it nor a program it runs can get the others back.

## Files

- `~/.config/candyroute`: settings, look, themes, and relays and this device's key (readable only by you)
- `~/.local/share/candyroute`: sessions, the log, the server list, your fonts and background pictures
