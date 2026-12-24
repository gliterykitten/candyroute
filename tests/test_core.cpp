// SPDX-License-Identifier: GPL-3.0-or-later
// The engine's logic and its readers, without a network.
#include <arpa/inet.h>
#include <signal.h>
#include <sys/socket.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sys/wait.h>
#include <unistd.h>

#include "core/prober.h"
#include "core/selector.h"
#include "core/stats.h"
#include "core/system.h"
#include "core/wgconf.h"

static int fails = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); ++fails; } } while (0)

using namespace cr;

static Summary sum(double median, double jitter, double loss) {
  Summary s; s.sent = 100; s.received = int(100 - loss); s.lossPct = loss; s.median = s.mean = median; s.jitter = jitter; s.p95 = median + jitter; s.min = s.max = median;
  return s;
}

static void stats() {
  Window w(10);
  CHECK(std::isnan(w.summary().median) && stability(w.summary()) == -1 && std::isinf(cost(w.summary())));   // nothing measured, nothing claimed
  w.add({1, 10}); w.add({3, 14}); w.add({2, 12}); w.add({4, -1}); w.add({5, 20});
  const auto s = w.summary();
  CHECK(s.sent == 5 && s.received == 4 && std::fabs(s.lossPct - 20) < 1e-9);
  CHECK(std::fabs(s.median - 13) < 1e-9 && std::fabs(s.jitter - (2 + 2 + 6) / 3.0) < 1e-9);
  w.add({6, -1}); w.add({7, -1});
  CHECK(std::fabs(w.silentFor(9) - 3) < 1e-9);
  w.add({30, 5});
  CHECK(w.samples().size() == 1);
  CHECK(stability(sum(120, 0.5, 0)) > stability(sum(10, 15, 2)));   // steady beats close
}

static void selector() {
  Selector sel;
  RouteView d{0, "Direct", sum(80, 2, 0), 0}, r{1, "Relay", sum(50, 2, 0), 0};
  CHECK(sel.choose({d, r}).slot == 1);
  r.recent = sum(78, 2, 0);
  CHECK(sel.choose({d, r}).slot == 0);              // a small gain is not worth a hop
  CHECK(sel.choose({d}).slot == 0);
  r.recent = sum(60, 1, 8);
  CHECK(sel.choose({d, r}).slot == 0);              // faster but losing packets
  r.recent = Summary{};
  CHECK(sel.choose({d, r}).slot == 0);

  Summary once = sum(80, 2, 3.3);
  once.sent = 30; once.received = 29;
  r.recent = sum(80, 2, 0);
  CHECK(sel.choose({{0, "Direct", once, 0}, r}).slot == 0);   // one lost packet is chance
  once.received = 25; once.lossPct = 16.7;
  CHECK(sel.choose({{0, "Direct", once, 0}, r}).slot == 1);   // five are not

  r.recent = sum(50, 2, 0);
  Selector live;
  live.switched(0);
  CHECK(!live.evaluate(10, 0, {d, r}));             // cooling down
  CHECK(!live.evaluate(59, 0, {d, r}));
  const auto go = live.evaluate(61, 0, {d, r});     // better since t=10
  CHECK(go && go->slot == 1 && !go->failover);
  Selector flap;
  int moves = 0;
  for (int t = 100; t < 400; ++t) {                 // better for 10 s, worse for 10 s: stay put
    r.recent = sum((t / 10) % 2 ? 50 : 110, 2, 0);
    if (flap.evaluate(t, 0, {d, r})) ++moves;
  }
  CHECK(moves == 0);
  Selector dead;
  dead.switched(100);
  r.recent = sum(50, 2, 0);
  r.silentFor = 5;
  const auto f = dead.evaluate(101, 1, {d, r});     // a dead route is left at once, cooldown or not
  CHECK(f && f->slot == 0 && f->failover);
  d.silentFor = 5;
  CHECK(!dead.evaluate(102, 1, {d, r}));            // the whole line is down: nowhere better to go
}

static void config() {
  const std::string k = "yAnz5TF+lXXJte14tji3zlMNq+hd2rYUIgJBgB3fBmk=";
  WgConf c;
  const std::string good = "[Interface]\nPrivateKey = " + k + "\nAddress = fd00::2/64, 10.0.0.2/32\nPostUp = touch /tmp/no\nDNS = 1.1.1.1\n[Peer]\nPublicKey=" + k +
                           "\nEndpoint = vpn.example.com:51820 # home\nAllowedIPs = 0.0.0.0/0\n";
  CHECK(parseWgConf(good, &c).empty());
  CHECK(c.address == "10.0.0.2" && c.endpointHost == "vpn.example.com" && c.endpointPort == 51820 && c.keepalive == 25);
  CHECK(!parseWgConf("hello", &c).empty());
  CHECK(!parseWgConf(good + "[Peer]\nPublicKey=" + k + "\n", &c).empty());
  CHECK(!validIfName("eth0;rm") && !validIfName("../x") && !validIfName("-x") && validIfName("enp3s0"));
  CHECK(!validKey(k + "\n") && !validIPv4("1.2.3.4 x") && validIP("::1"));
}

static void sys() {
  CHECK(publicIPv4("8.8.8.8") && !publicIPv4("192.168.1.1") && !publicIPv4("127.0.0.53") && !publicIPv4("100.64.1.1") && !publicIPv4("224.0.0.1") && !publicIPv4("172.31.0.1") && publicIPv4("172.32.0.1"));
  const pid_t pid = fork();
  if (pid == 0) { execle("/bin/sleep", "Z:\\games\\Cool Game\\CoolGame.exe", "20", nullptr, std::initializer_list<const char*>{"SteamAppId=4242", nullptr}.begin()); _exit(1); }
  usleep(150000);
  ProcScanner s;
  bool found = false;
  for (int round = 0; round < 2; ++round)
    for (const auto& p : s.scan())
      if (p.pid == pid) found = p.steamApp == 4242 && std::find(p.names.begin(), p.names.end(), "coolgame.exe") != p.names.end();
  CHECK(found);
  kill(pid, 9); waitpid(pid, nullptr, 0);
  // a connected UDP socket of ours shows up
  const int fd = socket(AF_INET, SOCK_DGRAM, 0);
  sockaddr_in to{}; to.sin_family = AF_INET; to.sin_port = htons(27015); inet_pton(AF_INET, "203.0.113.10", &to.sin_addr);
  if (connect(fd, reinterpret_cast<sockaddr*>(&to), sizeof to) == 0) {
    const auto c = connections({int(getpid())});
    CHECK(std::find(c.begin(), c.end(), Endpoint{"203.0.113.10", 27015, true}) != c.end());
  }
  close(fd);
}

// Which processes are one game. The numbers are made up, the shapes are Steam's, Proton's and Lutris's.
static void families() {
  const auto p = [](int pid, int parent, std::vector<std::string> names, std::string family = "", std::string prefix = "") { Proc x; x.pid = pid; x.parent = parent; x.names = std::move(names); x.family = std::move(family); x.prefix = std::move(prefix); return x; };
  const std::vector<Proc> all = {
      p(1, 0, {"systemd"}), p(10, 1, {"bash", "steam"}), p(11, 10, {"steamwebhelper"}),
      p(20, 10, {"reaper"}, "steam 5"), p(21, 20, {"game"}, "steam 5"), p(22, 21, {"voice"}), p(23, 22, {"voice-net"}), p(24, 21, {"steamwebhelper"}, "steam 5"),
      p(30, 1, {"wine64", "arena.exe"}, "steam 6", "/pfx/6"), p(31, 1, {"wineserver64"}, "", "/pfx/6"), p(32, 1, {"wineserver64"}, "", "/pfx/7"), p(33, 1, {"wine64", "services.exe"}, "", "/pfx/6"), p(34, 1, {"wine64", "anticheat.exe"}, "steam 6", "/pfx/6"),
      p(40, 1, {"firefox"}), p(41, 1, {"orphan"})};
  CHECK((wholeGame(all, {21}) == std::vector<int>{20, 21, 22, 23}));      // not Steam, not its web helper
  CHECK((wholeGame(all, {30}) == std::vector<int>{30, 31, 34}));          // its own Wine server, not another game's
  CHECK((wholeGame(all, {41}) == std::vector<int>{41}));                  // what init adopted has no family
  CHECK(wholeGame(all, {}).empty());
  CHECK(isWinePart(all[9]) && isWinePart(all[11]) && !isWinePart(all[8]));      // left over, they aren't a running game
  CHECK(isLauncher(all[1]) && isLauncher(p(9, 1, {"wine64-preloader", "battle.net.exe"})) && !isLauncher(p(9, 1, {"steam", "game"})));
}

static void prober() {
  // TCP to a port nobody listens on: a refusal is still a real round trip
  const auto r = probeOnce({{7, "", "127.0.0.1", Method::Tcp, 9, 0.05}}, 5);
  CHECK(r.size() == 5);
  for (const auto& x : r) CHECK(x.key == 7 && x.rtt >= 0 && x.rtt < 50);
  const auto bad = probeOnce({{1, "nope0", "127.0.0.1", Method::Tcp, 9, 0.05}}, 2);
  for (const auto& x : bad) CHECK(x.rtt < 0 && !x.error.empty());   // an error is never a number
}

int main() {
  stats(); selector(); config(); sys(); families(); prober();
  std::printf(fails ? "%d failed\n" : "core: all passed\n", fails);
  return fails != 0;
}
