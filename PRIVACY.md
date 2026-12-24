# Privacy

CandyRoute is a gaming route, not a tool for hiding. It doesn't make you anonymous.

## On your computer

Settings, games, relays and looks are in `~/.config/candyroute`. The history of sessions and a log of what CandyRoute did are in `~/.local/share/candyroute`. Under **Privacy** you can turn the history off and delete both. Keys are readable only by you. CandyRoute has no accounts and sends no statistics or reports.

## What goes through a server

Only the game you picked, only while CandyRoute is connected, and only its IPv4 connections. Programs in the same Wine prefix share its connection. Everything else on your computer keeps its normal way.

## What CandyRoute's servers handle

| What | How long |
| --- | --- |
| Your device's public key, its address in the tunnel, and the id of your pass | In memory, until about 100 seconds after the last packet |
| Your internet address, which WireGuard needs to answer you | In memory, for the same time |
| Your internet address, to limit how many requests it can make | In memory, a few minutes at most |
| Which addresses your game talks to, which any router needs to know | In memory, until each connection ends or times out |
| How many devices, refusals and errors there were | As numbers only, never with an address or key |

The servers don't look into game traffic or write it down, and they write no address or key to disk. Nothing is sold or shared. The one exception to "no addresses": SSH, the operator's own login, notes who tried to log in, and that is deleted after a week.

The server's hosting provider can see that your address exchanges encrypted packets with the server, as your internet provider can. The game sees the server's address in place of yours.

## Who else is contacted

- GitHub, for the signed server list.
- CandyRoute's servers in the region you chose, to measure them, once they exist, and the relays you added.
- Amazon data centres, to measure ping until your game's server is known.
- Your game's server, to measure ping.
- Quad9, only if you send your game's name lookups through the route.

**Privacy** in the app lists every computer it contacted since it opened.
