# Your own relay

A relay helps when your provider takes a detour to the game server. Rent a small server near the game server, or on the way there, with Debian, Ubuntu, Fedora or Arch.

Copy `setup-relay.sh` to it and run:

```bash
sudo bash setup-relay.sh
```

Paste what it prints into CandyRoute > Routes > Add a relay. Allow UDP port 51820 in your provider's firewall. Run the script again for each further computer. To remove the relay:

```bash
sudo bash setup-relay.sh --remove
```
