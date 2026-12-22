# CandyRoute

A gaming network optimizer for Linux. CandyRoute measures your normal connection and every other route you have to your game's server, at the same time. If another route is clearly better, only your game uses it. When you stop, your network is as it was before.

![The CandyRoute dashboard](docs/images/dashboard.png)

*Real measurements, but in this project's test network, where the normal path is slow on purpose. Your numbers depend on your connection.*

## Before you start

- **CandyRoute has no servers of its own.** The other routes are WireGuard relays you add (your own small server, or a VPN service that gives you a `.conf` file) or a second internet connection. Without one it can measure and diagnose, but there is nothing to switch to.
- **No program can beat distance.** A route helps when your provider takes a detour or drops packets. If direct is the best, CandyRoute says so and changes nothing.
- An open match stays on its route. Press Optimize before you join.
- Games that use IPv6 keep their normal route.
- Some games don't allow VPNs or relays. Check the rules of yours.

## Install on CachyOS or Arch

```bash
git clone https://github.com/gliterykitten/candyroute
```
```bash
cd candyroute/packaging/arch && makepkg -si
```

On other distributions you need Qt 6.4 or newer (base, declarative, svg), CMake, polkit, nftables, iproute2 and wireguard-tools:

```bash
cmake -S . -B build -DCMAKE_INSTALL_PREFIX=/usr && cmake --build build && sudo cmake --install build
```

## Use it

1. Choose a game in **Games**. Steam games are found on their own; others you add by their program.
2. Set your server region in **Game profile**.
3. Add a relay in **Routes**, if you have one. [How to set up your own](relay/README.md).
4. Press **Optimize**, type your password, and start the game.

While you play, CandyRoute keeps measuring direct too, so **Statistics** compares both over the same minutes. A route that dies is left after about five seconds.

## Make it yours

Ten pink themes, light and dark, or one made from any colour. Eight frames, from stitches to lace and ribbons. Backgrounds, patterns or your own picture, roundedness, shadows, fonts, spacing, three dashboards, and animations you can slow down or turn off. Changes show at once and are kept when you press Apply.

![Four looks](docs/images/looks.png)

## More

- [How it works](docs/ARCHITECTURE.md)
- [Benchmarks and targets](docs/BENCHMARKS.md)

Licence: GPL-3.0-or-later. The Rubik font is under the [OFL](assets/fonts/Rubik-OFL.txt).
