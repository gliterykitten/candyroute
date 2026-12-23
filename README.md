# CandyRoute

A gaming network optimizer for Linux. CandyRoute measures your normal connection and every other route you have to your game's server, at the same time. If another route is clearly better, only your game uses it. When you stop, your network is as it was before.

![The CandyRoute dashboard](docs/images/dashboard.png)

*Real measurements, but in this project's test network, where the normal path is slow on purpose. Your numbers depend on your connection.*

## Before you start

- **CandyRoute's own servers don't exist yet.** Everything for them is built and tested, and they start with Germany, the Netherlands, France, the United Kingdom and Poland. Each one shows up in the app once it runs and has passed its tests. Until then, the other routes are WireGuard relays you add (your own small server, or a VPN service that gives you a `.conf` file) or a second internet connection. Without one, CandyRoute can measure and diagnose, but there is nothing to switch to.
- **No program can beat distance.** A route helps when your provider takes a detour or drops packets. If direct is the best, CandyRoute says so and changes nothing.
- An open match stays on its route. Press Optimize before you join.
- Games that use IPv6 keep their normal route.
- It isn't made for hiding: CandyRoute doesn't make you anonymous. [Privacy](PRIVACY.md)
- Some games don't allow VPNs or relays. Check the rules of yours.

## Install on CachyOS or Arch

```bash
git clone https://github.com/gliterykitten/candyroute
```
```bash
cd candyroute/packaging/arch && makepkg -si
```

On other distributions you need Qt 6.4 or newer (base, declarative, svg), OpenSSL 3, CMake, polkit, nftables, iproute2 and wireguard-tools:

```bash
cmake -S . -B build -DCMAKE_INSTALL_PREFIX=/usr && cmake --build build && sudo cmake --install build
```

### As one file, without installing

Download the AppImage from [Releases](https://github.com/gliterykitten/candyroute/releases/latest), or make one with `packaging/appimage/build.sh`. Allow it to run, then open it:

```bash
chmod +x CandyRoute-1.0.0-x86_64.AppImage
```
```bash
./CandyRoute-1.0.0-x86_64.AppImage
```

Your system still needs polkit, nftables, iproute2 and wireguard-tools to move a game to another route. The installed package is the safer choice: its helper can only be changed by an administrator.

## Use it

1. Choose a game in **Games**. Steam games are found on their own; others you add by their program.
2. Set your server region in **Game profile**.
3. Add a relay in **Routes**, if you have one. [How to set up your own](relay/README.md).
4. Press **Optimize**, type your password, and start the game.

While you play, CandyRoute keeps measuring direct too, so **Statistics** compares both over the same minutes. A route that dies is left after about five seconds.

A match that is already open stays on the route it started with. The Dashboard says so, and the next match uses the better route.

### In the background

Closing the window sends CandyRoute to the system tray, and optimizing goes on. Click the candy to get the window back; it has a green light while a game is being optimized. A right click offers **Open CandyRoute**, **Start Optimization**, **Stop Optimization** and **Exit CandyRoute**. Exit stops optimizing, puts your network back and ends every part of CandyRoute.

**Settings** has *Open when I log in*, which starts CandyRoute in the tray. On a desktop without a tray, closing the window exits, so CandyRoute never runs where you can't see it.

- **KDE Plasma**: nothing to set up.
- **Hyprland**: your bar needs a tray, such as Waybar's `tray` module. Hyprland itself doesn't open programs at login from this setting; Settings then shows the one line to add, with a button to copy it.
- Minimizing goes to the tray only on X11. Wayland doesn't tell programs that they were minimized.

## Make it yours

Ten pink themes, light and dark, or one made from any colour, and as many of your own as you like, to save, share and load. Every colour, your own fonts, eight frames from stitches to lace and ribbons, patterns or your own picture, transparency, corners, shadows, spacing, three dashboards, and animations you can slow down or turn off. Changes show at once with undo, and are kept when you press Apply.

![Four looks](docs/images/looks.png)

## More

- [How it works](docs/ARCHITECTURE.md)
- [Benchmarks and targets](docs/BENCHMARKS.md)
- [Security](SECURITY.md) and [privacy](PRIVACY.md)
- [Running CandyRoute's servers](docs/SERVERS.md)

Licence: GPL-3.0-or-later. The Rubik font is under the [OFL](assets/fonts/Rubik-OFL.txt).
