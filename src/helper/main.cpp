// SPDX-License-Identifier: GPL-3.0-or-later
// candyroute-helper: the only part of CandyRoute that runs as root. The app
// starts it through polkit when a game needs a route other than the normal
// one, and talks to it over stdin/stdout, one command per line.
//
// It only ever ADDS things, all under CandyRoute's own names:
//   interfaces candyroute1..15, nftables table inet candyroute, one policy
//   rule per route (priority 5170), routing tables 51701..51715, and the
//   cgroup "candyroute" that holds the game's processes.
// The system's own routes, firewall and DNS are never edited. When stdin
// closes, because the app quit, crashed or was killed, everything is taken
// away again, and leftovers from a killed helper are removed at start.
//
// Only packets from the game's cgroup are marked, so nothing else on the
// computer changes its path. A connection keeps the route it started on.
// The kernel ties a socket to the cgroup it was opened in, so UDP sockets that
// the game had before are recognised by their ports instead.
// After the start it gives up every root power that this doesn't need.
// Whoever runs the other end of a tunnel can answer the game and nothing else:
// connections from there to this computer, or through it, are refused.
//
//   wg <slot> <private> <address> <public> <psk|-> <endpoint-ip> <port> <keepalive> <mtu|0>
//   uplink <slot> <device> <gateway|->
//   drop <slot>
//   game <pid>...           put processes into the game's cgroup
//   route <slot>            new connections use this route (0 = normal)
//   move <slot>             the same, and open connections are moved too
//   fresh <slot>            the game has only just started: what it sent a moment ago (UDP) takes the route too
//   dns <address|->         the game's own name lookups go through its tunnel to this resolver
//   wifi <device>           no Wi-Fi power saving until the end
//   strict <on|off>         the game has no way around its route: no IPv6, and nothing if the route is gone
//   verify <slot>           ok only if the route really works for the game's packets right now
//   reset                   everything back as it was, ready for another game
//   flows                   what the game talks to: "flow ip proto port slot packets",
//                           and what answered through a route: "back ip proto port slot packets"
//   quit
// Every command is answered by "ok <command>" or "err <command> <why>".
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/capability.h>
#include <linux/netfilter/nfnetlink.h>
#include <linux/netfilter/nfnetlink_conntrack.h>
#include <linux/netlink.h>
#include <net/if.h>
#include <poll.h>
#include <signal.h>
#include <sys/file.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iterator>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "core/wgconf.h"

namespace {

constexpr int kSlots = 15;
constexpr uint32_t kMark = 0x43520000;   // "CR"
const char* const kJournal = "/run/candyroute.restore";   // settings to put back, should this be killed

using Args = std::vector<std::string>;

std::string ifName(int slot) { return "candyroute" + std::to_string(slot); }
std::string table(int slot) { return std::to_string(51700 + slot); }
std::string mark(int slot) { char b[16]; std::snprintf(b, sizeof b, "0x%08x", kMark + unsigned(slot)); return b; }
bool exists(const std::string& p) { struct stat st{}; return stat(p.c_str(), &st) == 0; }
bool device(const std::string& n) { return if_nametoindex(n.c_str()) != 0; }
std::string slurp(const std::string& p) { std::ifstream f(p); return {std::istreambuf_iterator<char>(f), {}}; }
bool spit(const std::string& p, const std::string& v) { std::ofstream f(p); f << v; f.flush(); return bool(f); }

struct Result { int code = -1; std::string out; };

// Runs a program directly (no shell) with a clean environment.
Result run(const Args& a, const std::string& input = {}) {
  int in[2], out[2];
  if (pipe2(in, O_CLOEXEC) || pipe2(out, O_CLOEXEC)) return {-1, std::strerror(errno)};
  const pid_t pid = fork();
  if (pid == 0) {
    dup2(in[0], 0); dup2(out[1], 1); dup2(out[1], 2);
    sigset_t none; sigemptyset(&none); sigprocmask(SIG_SETMASK, &none, nullptr);
    std::vector<char*> v;
    for (const auto& s : a) v.push_back(const_cast<char*>(s.c_str()));
    v.push_back(nullptr);
    clearenv();
    setenv("PATH", "/usr/bin:/usr/sbin:/bin:/sbin:/usr/local/bin", 1);
    setenv("LC_ALL", "C", 1);
    execvp(v[0], v.data());
    _exit(127);
  }
  close(in[0]); close(out[1]);
  if (pid < 0) { close(in[1]); close(out[0]); return {-1, std::strerror(errno)}; }
  size_t off = 0;
  while (off < input.size()) { const ssize_t n = write(in[1], input.data() + off, input.size() - off); if (n <= 0) break; off += size_t(n); }
  close(in[1]);
  Result r;
  char buf[4096];
  for (ssize_t n; (n = read(out[0], buf, sizeof buf)) > 0;) r.out.append(buf, size_t(n));
  close(out[0]);
  int st = 0;
  waitpid(pid, &st, 0);
  r.code = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
  if (r.code == 127 && r.out.empty()) r.out = a[0] + " is not installed";
  while (!r.out.empty() && r.out.back() == '\n') r.out.pop_back();
  return r;
}

struct Fail { std::string why; };
void must(const Args& a, const std::string& input = {}) {
  const Result r = run(a, input);
  if (r.code != 0) throw Fail{r.out.empty() ? a[0] + " failed" : r.out.substr(0, r.out.find('\n'))};
}

class Router {
 public:
  Router() {
    std::ifstream m("/proc/mounts");
    for (std::string line; std::getline(m, line);) {
      std::istringstream in(line);
      std::string dev, at, type;
      in >> dev >> at >> type;
      if (type == "cgroup2") { cgroupRoot_ = at; break; }
    }
    const char* u = getenv("PKEXEC_UID");
    if (!u) u = getenv("SUDO_UID");
    if (u) uid_ = std::atoi(u);
  }

  void clean() {   // also run at start, for whatever a killed helper left
    if (nft_ && !used_.empty()) try { route(0, true); } catch (const Fail&) {}
    if (!cgroupRoot_.empty() && exists(cgroup())) {
      std::istringstream in(slurp(cgroup() + "/cgroup.procs"));
      for (std::string pid; in >> pid;) {
        const auto home = homes_.find(pid);
        if (home == homes_.end() || !spit(cgroupRoot_ + home->second + "/cgroup.procs", pid)) spit(cgroupRoot_ + "/cgroup.procs", pid);
      }
      for (int i = 0; i < 20 && rmdir(cgroup().c_str()) != 0 && errno == EBUSY; ++i) usleep(20000);
    }
    homes_.clear();
    run({"nft", "delete", "table", "inet", "candyroute"});
    nft_ = false;
    for (int i = 0; i < 64 && run({"ip", "-4", "rule", "del", "pref", "5170"}).code == 0; ++i) {}
    for (int s = 1; s <= kSlots; ++s) {
      if (device(ifName(s))) run({"ip", "link", "del", ifName(s)});
      if (used_.count(s) || first_) run({"ip", "-4", "route", "flush", "table", table(s)});
    }
    old_.clear();
    used_.clear();
    std::istringstream j(slurp(kJournal));
    for (std::string what, name, value; j >> what >> name >> value;) {
      if (!cr::validIfName(name)) continue;
      if (what == "rp" && value.size() == 1) spit("/proc/sys/net/ipv4/conf/" + name + "/rp_filter", value);
      if (what == "wifi") run({"iw", "dev", name, "set", "power_save", "on"});
    }
    unlink(kJournal);
    slot_ = 0;
    strict_ = false;
    dns_.clear();
    lines_.clear();
    first_ = false;
  }

  void wg(const Args& a) {
    need(a, 10);
    const int s = slot(a[1]);
    if (!cr::validKey(a[2]) || !cr::validIPv4(a[3]) || !cr::validKey(a[4]) || (a[5] != "-" && !cr::validKey(a[5])) || !cr::validIP(a[6])) throw Fail{"bad tunnel settings"};
    const int port = num(a[7], 1, 65535), keep = num(a[8], 0, 65535), mtu = num(a[9], 0, 9000);
    drop(s);
    guard();
    const std::string dev = ifName(s);
    if (const Result r = run({"ip", "link", "add", dev, "type", "wireguard"}); r.code != 0) {
      // no WireGuard in the kernel: its userspace version does the same job
      if (run({"wireguard-go", dev}).code != 0) throw Fail{"WireGuard is not available (" + r.out + ")"};
    }
    used_.insert(s);
    try {
      const bool v6 = a[6].find(':') != std::string::npos;
      must({"wg", "setconf", dev, "/dev/stdin"},
           "[Interface]\nPrivateKey = " + a[2] + "\n[Peer]\nPublicKey = " + a[4] + "\n" +
           (a[5] == "-" ? "" : "PresharedKey = " + a[5] + "\n") + "Endpoint = " + (v6 ? "[" + a[6] + "]" : a[6]) + ":" + std::to_string(port) +
           "\nPersistentKeepalive = " + std::to_string(keep) + "\nAllowedIPs = 0.0.0.0/0\n");
      must({"ip", "-4", "addr", "add", a[3] + "/32", "dev", dev});
      if (mtu) must({"ip", "link", "set", dev, "mtu", std::to_string(mtu)});
      must({"ip", "link", "set", dev, "up"});
      spit("/proc/sys/net/ipv4/conf/" + dev + "/rp_filter", "2");
      if (!dns_.empty()) local(s);
      must({"ip", "-4", "route", "add", "default", "dev", dev, "table", table(s)});
      if (strict_) deadEnd(s);
      must({"ip", "-4", "rule", "add", "pref", "5170", "fwmark", mark(s), "table", table(s)});
    } catch (...) { drop(s); throw; }
  }

  void uplink(const Args& a) {
    need(a, 4);
    const int s = slot(a[1]);
    if (!cr::validIfName(a[2]) || !device(a[2])) throw Fail{"no such network device"};
    if (a[3] != "-" && !cr::validIPv4(a[3])) throw Fail{"bad gateway"};
    drop(s);
    used_.insert(s);
    try {
      Args r{"ip", "-4", "route", "add", "default"};
      if (a[3] != "-") { r.push_back("via"); r.push_back(a[3]); }
      for (const auto& x : {std::string("dev"), a[2], std::string("table"), table(s)}) r.push_back(x);
      must(r);
      lines_[s] = a[2];
      if (strict_) deadEnd(s);
      must({"ip", "-4", "rule", "add", "pref", "5170", "fwmark", mark(s), "table", table(s)});
      // strict reverse-path checks would drop the answers; loose ones don't
      const std::string rp = "/proc/sys/net/ipv4/conf/" + a[2] + "/rp_filter", was = slurp(rp).substr(0, 1);
      if (was != "2" && (was == "1" || slurp("/proc/sys/net/ipv4/conf/all/rp_filter").substr(0, 1) == "1")) { journal("rp " + a[2] + " " + was); spit(rp, "2"); }
    } catch (...) { drop(s); throw; }
  }

  // Open connections leave a route before it goes: a packet for a route that
  // just vanished is refused, and the game would see a network error.
  void drop(int s) {
    if (nft_ && used_.count(s)) try { route(slot_ == s ? 0 : slot_, true); } catch (const Fail&) {}
    while (run({"ip", "-4", "rule", "del", "pref", "5170", "fwmark", mark(s)}).code == 0) {}
    if (used_.count(s)) run({"ip", "-4", "route", "flush", "table", table(s)});
    if (device(ifName(s))) run({"ip", "link", "del", ifName(s)});
    used_.erase(s);
    lines_.erase(s);
  }

  void game(const Args& a) {
    prepare();
    std::string why;
    for (size_t i = 1; i < a.size(); ++i) {
      const std::string pid = std::to_string(num(a[i], 2, 1 << 22));
      struct stat st{};
      if (stat(("/proc/" + pid).c_str(), &st) != 0) continue;   // already gone
      if (uid_ >= 0 && int(st.st_uid) != uid_) { why = "process " + pid + " belongs to someone else"; continue; }
      std::string home;
      std::istringstream in(slurp("/proc/" + pid + "/cgroup"));
      for (std::string line; std::getline(in, line);)
        if (line.rfind("0::", 0) == 0) home = line.substr(3);
      if (home == "/candyroute") continue;
      if (spit(cgroup() + "/cgroup.procs", pid)) homes_[pid] = home;
      else if (exists("/proc/" + pid)) why = "process " + pid + " could not be moved: " + std::strerror(errno);
    }
    ports();
    if (!why.empty()) throw Fail{why};
  }

  // Its first packets may have left before it was noticed. No match is under
  // way yet, so they are sent again over the route. TCP stays as it is: a
  // login or a download would break.
  void fresh(int s) {
    if (s != slot_ || !nft_) throw Fail{"that route is not in use"};
    const std::string early = mark(kSlots + 1);
    must({"nft", "-f", "-"}, "table inet candyroute {\n"
                             " chain hold { type filter hook input priority mangle; policy accept; ct state new ip saddr . meta l4proto . th sport @seen drop; }\n"
                             " chain early { type filter hook output priority mangle + 1; policy accept; meta l4proto udp ct mark " + mark(0) + " ct mark set " + early + "; }\n"
                             "}\n");
    std::string why;
    usleep(150000);
    try { forget({kSlots + 1}); } catch (const Fail& f) { why = f.why; }
    usleep(300000);
    run({"nft", "delete", "chain", "inet", "candyroute", "hold"});
    run({"nft", "delete", "chain", "inet", "candyroute", "early"});
    if (!why.empty()) throw Fail{why};
  }
  void route(int s, bool move) {
    if (s && !used_.count(s)) throw Fail{"that route is not set up"};
    slot_ = s;
    prepare();
    rules();
    if (!move) return;
    // Answers still under way on the old path would bring the old connection
    // back before the game's next packet; hold those for a moment.
    must({"nft", "-f", "-"}, "table inet candyroute { chain hold { type filter hook input priority mangle; policy accept;\n"
                             " ct state new ip saddr . meta l4proto . th sport @seen drop\n}\n}\n");
    std::string why;
    std::vector<int> others;
    for (int i = 0; i <= kSlots; ++i) if (i != s) others.push_back(i);
    try {
      forget(others);
      usleep(150000);      // what was open before the game was noticed gets its mark with its next packet
      if (s) forget({0});
    } catch (const Fail& f) { why = f.why; }
    usleep(250000);
    run({"nft", "delete", "chain", "inet", "candyroute", "hold"});
    if (!why.empty()) throw Fail{why};
  }

  // Lookups that the game sends itself. Those it leaves to a system service are
  // that service's, and take the normal way.
  void dns(const std::string& to) {
    if (to != "-" && !cr::validIPv4(to)) throw Fail{"bad address"};
    dns_ = to == "-" ? "" : to;
    if (!dns_.empty()) for (const int s : used_) if (device(ifName(s))) local(s);
    if (nft_) rules();
  }

  void strict(const std::string& on) {
    if (on != "on" && on != "off") throw Fail{"on or off"};
    strict_ = on == "on";
    for (const int s : used_) if (strict_) deadEnd(s); else run({"ip", "-4", "route", "del", "unreachable", "default", "table", table(s), "metric", kLast});
    if (nft_) rules();
  }

  // Nothing here is taken for granted: the tunnel's other end has answered, the
  // game's rules are in place and the kernel sends such a packet into the route.
  void verify(int s) {
    if (!used_.count(s)) throw Fail{"it is not set up"};
    const std::string dev = lines_.count(s) ? lines_[s] : ifName(s);
    if (!device(dev)) throw Fail{"its network device is gone"};
    if (!lines_.count(s)) {
      const std::string said = run({"wg", "show", dev, "latest-handshakes"}).out;
      const auto tab = said.rfind('\t');
      const long long at = tab == std::string::npos ? 0 : std::atoll(said.c_str() + tab + 1);
      if (at <= 0) throw Fail{"its server has not answered yet"};
      if (std::time(nullptr) - at > 200) throw Fail{"its server stopped answering"};   // a tunnel in use shakes hands every two minutes
    }
    prepare();
    const std::string to = run({"ip", "-4", "route", "get", "9.9.9.9", "mark", mark(s)}).out;
    if ((" " + to + " ").find(" dev " + dev + " ") == std::string::npos) throw Fail{"packets would not take it"};
    if (!exists(cgroup() + "/cgroup.procs")) throw Fail{"the game's group is gone"};
    const Result out = run({"nft", "list", "chain", "inet", "candyroute", "out"}), game = run({"nft", "list", "chain", "inet", "candyroute", "game"});
    if (out.code || game.code || out.out.find("goto game") == std::string::npos || game.out.find("meta mark set ct mark") == std::string::npos) throw Fail{"the game's rules are gone"};
  }

  void wifi(const std::string& dev) {
    if (!cr::validIfName(dev) || !device(dev)) throw Fail{"no such network device"};
    const Result r = run({"iw", "dev", dev, "get", "power_save"});
    if (r.code != 0) throw Fail{r.out};
    if (r.out.find(": on") == std::string::npos) return;
    journal("wifi " + dev + " on");
    must({"iw", "dev", dev, "set", "power_save", "off"});
  }

  void flows() {
    if (!nft_) return;
    ports();
    if (strict_ && slot_) forget({0});
    static const std::regex one(R"((\d+\.\d+\.\d+\.\d+) \. (\w+) \. (\d+) \. (0x[0-9a-f]+)[^,}]*?packets (\d+))");
    for (const auto& [set, word] : {std::pair{"via", "flow"}, {"back", "back"}}) {
      const std::string text = run({"nft", "-n", "list", "set", "inet", "candyroute", set}).out;
      for (std::sregex_iterator it(text.begin(), text.end(), one), end; it != end; ++it) {
        const std::string p = (*it)[2] == "17" ? "udp" : (*it)[2] == "6" ? "tcp" : (*it)[2].str();
        std::printf("%s %s %s %s %lu %s\n", word, (*it)[1].str().c_str(), p.c_str(), (*it)[3].str().c_str(), std::stoul((*it)[4].str(), nullptr, 16) - kMark, (*it)[5].str().c_str());
      }
    }
  }

  // Root can do everything; from here on this can only do network settings,
  // look at the game's processes and move them. Neither it nor what it runs can get more.
  static void giveUp() {
    const uint64_t keep = 1ULL << CAP_NET_ADMIN | 1ULL << CAP_NET_RAW | 1ULL << CAP_DAC_OVERRIDE | 1ULL << CAP_SYS_PTRACE;
    prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0);
    for (int c = 0; c < 64; ++c) if (!(keep >> c & 1)) prctl(PR_CAPBSET_DROP, c, 0, 0, 0);
    __user_cap_header_struct h{_LINUX_CAPABILITY_VERSION_3, 0};
    __user_cap_data_struct d[2]{};
    if (syscall(SYS_capget, &h, d) != 0) return;
    for (int i = 0; i < 2; ++i) { const auto k = uint32_t(keep >> (32 * i)); d[i].permitted &= k; d[i].effective &= k; d[i].inheritable = 0; }
    syscall(SYS_capset, &h, d);
  }

  static int num(const std::string& s, int lo, int hi) {
    char* end = nullptr;
    const long v = std::strtol(s.c_str(), &end, 10);
    if (s.empty() || *end || v < lo || v > hi) throw Fail{"bad number"};
    return int(v);
  }
  static int slot(const std::string& s) { return num(s, 1, kSlots); }
  static void need(const Args& a, size_t n) { if (a.size() != n) throw Fail{"wrong number of values"}; }

  static constexpr const char* kLast = "4000000";

 private:
  // Behind the route's own way there is none, should its device vanish.
  static void deadEnd(int s) { run({"ip", "-4", "route", "replace", "unreachable", "default", "table", table(s), "metric", kLast}); }
  std::string cgroup() const { return cgroupRoot_ + "/candyroute"; }
  void journal(const std::string& line) {
    std::ofstream f(kJournal, std::ios::app);
    f << line << "\n";
  }

  // Lets a lookup meant for 127.0.0.53 leave through our own tunnel. The guard
  // keeps the other end from using that.
  static void local(int s) { spit("/proc/sys/net/ipv4/conf/" + ifName(s) + "/route_localnet", "1"); }

  void guard() {
    must({"nft", "-f", "-"},
         "table inet candyroute { chain guard { type filter hook input priority filter - 5; policy accept; }\n chain through { type filter hook forward priority filter - 5; policy accept; }\n}\n"
         "flush chain inet candyroute guard\nflush chain inet candyroute through\n"
         "table inet candyroute { chain guard { iifname \"candyroute*\" ct state != { established, related } drop\n}\n chain through { iifname \"candyroute*\" drop\n}\n}\n");
  }

  // The local UDP ports of every process in the game's cgroup.
  void ports() {
    char ours[64] = {}, theirs[64];
    if (readlink("/proc/self/ns/net", ours, sizeof ours - 1) < 0) return;
    std::set<std::string> inodes;
    std::istringstream procs(slurp(cgroup() + "/cgroup.procs"));
    for (std::string pid; procs >> pid;) {
      const std::string dir = "/proc/" + pid;
      std::memset(theirs, 0, sizeof theirs);
      if (readlink((dir + "/ns/net").c_str(), theirs, sizeof theirs - 1) < 0 || std::strcmp(ours, theirs) != 0) continue;   // its ports are not ours
      DIR* fds = opendir((dir + "/fd").c_str());
      if (!fds) continue;
      while (const dirent* e = readdir(fds)) {
        char to[64] = {};
        if (readlink((dir + "/fd/" + e->d_name).c_str(), to, sizeof to - 1) > 0 && std::strncmp(to, "socket:[", 8) == 0) inodes.insert(std::string(to + 8, std::strcspn(to + 8, "]")));
      }
      closedir(fds);
    }
    std::set<unsigned> now;
    for (const char* f : {"/proc/self/net/udp", "/proc/self/net/udp6"}) {     // udp6: many games use one socket for both
      std::istringstream in(slurp(f));
      std::string line;
      std::getline(in, line);
      while (std::getline(in, line)) {
        std::istringstream l(line);
        std::string no, local, remote, state, queues, timer, retrans, uid, timeout, inode;
        l >> no >> local >> remote >> state >> queues >> timer >> retrans >> uid >> timeout >> inode;
        const auto colon = local.rfind(':');
        if (colon != std::string::npos && inodes.count(inode)) now.insert(unsigned(std::strtoul(local.c_str() + colon + 1, nullptr, 16)));
      }
    }
    now.erase(0);
    if (now == old_) return;
    std::string list;
    for (const unsigned p : now) list += (list.empty() ? "" : ", ") + std::to_string(p);
    if (run({"nft", "-f", "-"}, "flush set inet candyroute old\n" + (list.empty() ? "" : "add element inet candyroute old { " + list + " }\n")).code == 0) old_ = now;
  }

  void prepare() {
    if (nft_) return;
    if (cgroupRoot_.empty()) throw Fail{"this system has no cgroup v2"};
    if (mkdir(cgroup().c_str(), 0755) != 0 && errno != EEXIST) throw Fail{std::string("cgroup: ") + std::strerror(errno)};
    // nft looks cgroups up below /sys/fs/cgroup, the kernel compares by id
    const std::string base = "/sys/fs/cgroup";
    const std::string path = (cgroupRoot_.size() > base.size() ? cgroupRoot_.substr(base.size() + 1) + "/" : "") + "candyroute";
    must({"nft", "-f", "-"},
         "table inet candyroute {\n"
         " set seen { type ipv4_addr . inet_proto . inet_service; flags dynamic,timeout; timeout 30s; size 4096; }\n"
         " set via { type ipv4_addr . inet_proto . inet_service . mark; flags dynamic,timeout; timeout 30s; size 4096; counter; }\n"
         " set back { type ipv4_addr . inet_proto . inet_service . mark; flags dynamic,timeout; timeout 30s; size 4096; counter; }\n"
         " set old { type inet_service; }\n"
         " chain in { type filter hook input priority mangle; policy accept; ct mark " + mark(1) + "-" + mark(kSlots) + " meta l4proto { tcp, udp } update @back { ip saddr . meta l4proto . th sport . ct mark }; }\n"
         " chain game { }\n"
         " chain dns { type nat hook output priority -100; policy accept; }\n"
         " chain out { type route hook output priority mangle; policy accept; socket cgroupv2 level 1 \"" + path + "\" goto game; udp sport @old goto game; }\n"
         " chain nat { type nat hook postrouting priority srcnat; policy accept; ct mark " + mark(1) + "-" + mark(kSlots) + " masquerade; }\n"
         "}\n");
    nft_ = true;
    rules();
  }

  void rules() {
    const std::string marks = mark(1) + "-" + mark(kSlots);
    const bool ask = !dns_.empty() && slot_ && device(ifName(slot_));
    must({"nft", "-f", "-"},
         "flush chain inet candyroute game\nflush chain inet candyroute dns\n" +
         std::string(dns_.empty() ? "" : "table inet candyroute { chain dns { ct mark " + marks + " meta l4proto { tcp, udp } th dport 53 dnat ip to " + dns_ + "\n}\n}\n") +
         "table inet candyroute { chain game {\n" +
         std::string(strict_ && slot_ ? " meta nfproto ipv6 ip6 daddr 2000::/3 reject\n" : "") +      // the game then tries IPv4
         " meta nfproto != ipv4 return\n" +
         std::string(ask ? " meta l4proto { tcp, udp } th dport 53 ct status & confirmed == 0 ct mark 0 ct mark set " + mark(slot_) + "\n" : "") +
         std::string(dns_.empty() ? "" : " meta l4proto { tcp, udp } th dport 53 ct mark " + marks + " meta mark set ct mark return\n") +
         " ip daddr { 0.0.0.0/8, 10.0.0.0/8, 100.64.0.0/10, 127.0.0.0/8, 169.254.0.0/16, 172.16.0.0/12, 192.168.0.0/16, 224.0.0.0/3 } return\n"
         " meta l4proto { tcp, udp } update @seen { ip daddr . meta l4proto . th dport }\n"
         " ct status & confirmed == 0 ct mark 0 ct mark set " + mark(slot_) + "\n"
         " ct mark 0 ct mark set " + mark(0) + "\n" +        // under way before: it stays, until it has to be moved
         std::string(strict_ && slot_ ? " ct mark " + mark(0) + " drop\n" : "") +      // or not even that; flows() has it start again
         " update @via { ip daddr . meta l4proto . th dport . ct mark }\n"
         " ct mark " + mark(1) + "-" + mark(kSlots) + " meta mark set ct mark\n"
         "}\n}\n");
  }

  // Makes the kernel forget the game's connections on these routes; their next
  // packet is then treated as new and takes the current route.
  void forget(const std::vector<int>& marks) {
    const int fd = socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC, NETLINK_NETFILTER);
    if (fd < 0) return;
    for (const int s : marks) {
      struct { nlmsghdr h; nfgenmsg g; nlattr a1; uint32_t mark; nlattr a2; uint32_t mask; } m{};
      m.h.nlmsg_len = sizeof m;
      m.h.nlmsg_type = NFNL_SUBSYS_CTNETLINK << 8 | IPCTNL_MSG_CT_DELETE;
      m.h.nlmsg_flags = NLM_F_REQUEST | NLM_F_ACK;
      m.g.nfgen_family = AF_INET;
      m.a1 = {8, CTA_MARK}; m.mark = htonl(kMark + unsigned(s));
      m.a2 = {8, CTA_MARK_MASK}; m.mask = 0xffffffff;
      sockaddr_nl to{};
      to.nl_family = AF_NETLINK;
      sendto(fd, &m, sizeof m, 0, reinterpret_cast<sockaddr*>(&to), sizeof to);
      char buf[512];
      if (recv(fd, buf, sizeof buf, 0) >= ssize_t(sizeof(nlmsghdr) + sizeof(nlmsgerr))) {
        const auto* e = reinterpret_cast<nlmsgerr*>(buf + sizeof(nlmsghdr));
        if (e->error && e->error != -ENOENT) { close(fd); throw Fail{std::string("open connections stay: ") + std::strerror(-e->error)}; }
      }
    }
    close(fd);
  }

  std::string cgroupRoot_;
  int uid_ = -1;
  int slot_ = 0;
  std::string dns_;
  bool nft_ = false, first_ = true, strict_ = false;
  std::map<int, std::string> lines_;           // slot -> the device of another internet connection
  std::set<int> used_;
  std::set<unsigned> old_;                     // ports in the set "old"
  std::map<std::string, std::string> homes_;   // pid -> the cgroup it came from
};

int gSignal[2];

// False when it is time to go.
bool handle(Router& r, const std::string& line) {
  Args a;
  std::istringstream in(line);
  for (std::string w; in >> w;) a.push_back(w);
  if (a.empty()) return true;
  const std::string& c = a[0];
  if (c == "quit") return false;
  try {
    if (c == "wg") r.wg(a);
    else if (c == "uplink") r.uplink(a);
    else if (c == "drop") { Router::need(a, 2); r.drop(Router::slot(a[1])); }
    else if (c == "game") r.game(a);
    else if (c == "fresh") { Router::need(a, 2); r.fresh(Router::num(a[1], 1, kSlots)); }
    else if (c == "route" || c == "move") { Router::need(a, 2); r.route(Router::num(a[1], 0, kSlots), c == "move"); }
    else if (c == "dns") { Router::need(a, 2); r.dns(a[1]); }
    else if (c == "strict") { Router::need(a, 2); r.strict(a[1]); }
    else if (c == "verify") { Router::need(a, 2); r.verify(Router::slot(a[1])); }
    else if (c == "reset") { r.clean(); }
    else if (c == "wifi") { Router::need(a, 2); r.wifi(a[1]); }
    else if (c == "flows") r.flows();
    else throw Fail{"unknown command"};
    std::printf("ok %s\n", line.substr(0, c == "wg" ? line.find(' ', 3) : line.size()).c_str());   // never echo a key
  } catch (const Fail& f) {
    std::printf("err %s %s\n", c == "wg" || c == "uplink" || c == "verify" ? (c + " " + (a.size() > 1 ? a[1] : "?")).c_str() : c.c_str(), f.why.c_str());
  }
  std::fflush(stdout);
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  if (geteuid() != 0) { std::fprintf(stderr, "candyroute-helper must run as root; CandyRoute starts it through polkit.\n"); return 1; }
  umask(022);
  const int lock = open("/run/candyroute.lock", O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW, 0600);
  if (lock < 0 || flock(lock, LOCK_EX | LOCK_NB) != 0) { std::printf("err start CandyRoute is already optimizing in another window\n"); return 1; }

  signal(SIGPIPE, SIG_IGN);
  if (pipe2(gSignal, O_CLOEXEC | O_NONBLOCK)) return 1;
  for (const int s : {SIGTERM, SIGINT, SIGHUP}) signal(s, [](int) { [[maybe_unused]] auto n = write(gSignal[1], "x", 1); });

  Router::giveUp();
  Router r;
  r.clean();
  if (argc > 1 && std::strcmp(argv[1], "--clean") == 0) return 0;
  std::printf("ok start\n");
  std::fflush(stdout);

  std::string pending;
  bool go = true;
  while (go) {
    pollfd p[2] = {{0, POLLIN, 0}, {gSignal[0], POLLIN, 0}};
    if (poll(p, 2, -1) < 0) { if (errno == EINTR) continue; break; }
    if (p[1].revents) break;
    char buf[4096];
    const ssize_t n = read(0, buf, sizeof buf);
    if (n <= 0) break;   // the app is gone
    pending.append(buf, size_t(n));
    if (pending.size() > 65536) break;
    for (size_t e; go && (e = pending.find('\n')) != std::string::npos;) { go = handle(r, pending.substr(0, e)); pending.erase(0, e + 1); }
  }
  r.clean();
  std::printf("ok quit\n");
  return 0;
}
