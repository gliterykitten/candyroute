# Benchmarks and targets

## Measured so far

In an Ubuntu 24.04 container, not on a gaming PC:

| Target | Result |
| --- | --- |
| A dead route is left within 6 s, and an open match goes on | 4.8 to 5.0 s |
| Nothing is left behind after stopping, or after a kill and `--clean` | rules, routes, interfaces and nftables identical |
| Less than 1 % CPU while idle | 0.05 % |
| Less than 250 MB memory | 206 MB, 95 MB of it private |

The test network (`tests/net/world.sh`) has a direct path of about 67 ms and a relay path of under 1 ms. CandyRoute found the server, chose the relay and moved the game there. That shows the mechanism works. It says nothing about what you will gain at home.

**Not measured:** real game servers, real relays, a CachyOS PC, and ExitLag or any similar service. CandyRoute therefore makes no claim to be better than them.

## Measure your own connection

Direct against a relay, at the same moment, while CandyRoute is optimizing:

```bash
candyroute-bench SERVER --via candyroute1 --seconds 300 --csv result.csv
```

To compare with another service, use the same computer, cable, game server and evening. Take turns of five minutes: direct, CandyRoute, the other one, and again at least three times. Compare median ping, the slowest 5 %, jitter and loss. Differences smaller than those between two turns of the same service mean nothing.

## Run the tests

```bash
ctest --test-dir build --output-on-failure -j4
```

These two send real packets through network namespaces. They need root, Python and `ethtool`:

```bash
sudo tests/net/test_helper.sh build
```
```bash
sudo tests/net/test_app.sh build
```
```bash
sudo tests/net/test_auto.sh build
```
