# Your own relay

A relay helps when your provider takes a detour to the game server. Rent a small server near the game server, or on the way there, with Debian, Ubuntu, Fedora or Arch.

Connect to it and run:

```bash
curl -fLO https://raw.githubusercontent.com/gliterykitten/candyroute/main/relay/setup-relay.sh
```
```bash
sudo bash setup-relay.sh
```

If the server only knows a private address, as at Oracle, it asks for the public one: the address you connected to.

Paste what it prints into CandyRoute > Routes > Add a relay. Allow UDP port 51820 in your provider's firewall. Run the script again for each further computer. To remove the relay:

```bash
sudo bash setup-relay.sh --remove
```
