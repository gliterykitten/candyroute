// SPDX-License-Identifier: GPL-3.0-or-later
#include "system.h"

#include <arpa/inet.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>

namespace cr {
namespace {

std::string slurp(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(f), {}};
}

std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
  return s;
}

std::string baseLower(std::string s) {
  if (const auto p = s.find_last_of("/\\"); p != std::string::npos) s = s.substr(p + 1);
  return lower(std::move(s));
}

uint64_t startTime(const std::string& dir, int* parent) {
  const std::string s = slurp(dir + "/stat");
  const auto p = s.rfind(')');   // the name may hold spaces and brackets
  if (p == std::string::npos) return 0;
  std::istringstream in(s.substr(p + 1));
  std::string skip;
  in >> skip >> *parent;
  for (int i = 5; i < 22; ++i) in >> skip;
  uint64_t v = 0;
  in >> v;
  return v;
}

// Wine shows this computer's files as drive Z:
std::string plainPath(std::string s) {
  std::replace(s.begin(), s.end(), '\\', '/');
  if (s.size() > 3 && (s[0] == 'Z' || s[0] == 'z') && s[1] == ':' && s[2] == '/') s.erase(0, 2);
  return lower(s);
}

bool isServer(const Proc& p) { return !p.names.empty() && p.names[0].rfind("wineserver", 0) == 0; }
bool isWine(const Proc& p) { return isServer(p) || std::any_of(p.names.begin(), p.names.end(), [](const std::string& n) { return n.size() > 4 && n.ends_with(".exe"); }); }

Proc look(int pid, uint64_t start, const std::string& dir) {
  Proc p;
  p.pid = pid; p.start = start;
  char link[4096];
  if (const ssize_t n = readlink((dir + "/exe").c_str(), link, sizeof link); n > 0) {
    std::string e(link, size_t(n));
    if (const auto d = e.find(" (deleted)"); d != std::string::npos) e.resize(d);
    p.names.push_back(baseLower(e));
    p.paths.push_back(lower(e));
  }
  const std::string raw = slurp(dir + "/cmdline");
  for (size_t i = 0, k = 0; i < raw.size(); ++k) {
    const std::string arg = raw.c_str() + i;
    i += arg.size() + 1;
    const std::string b = baseLower(arg);
    if ((k == 0 || (b.size() > 4 && b.ends_with(".exe"))) && !b.empty()) { p.names.push_back(b); p.paths.push_back(plainPath(arg)); }
    if (arg.rfind("AppId=", 0) == 0 && p.cmdline.ends_with(" SteamLaunch")) p.steamApp = std::atoi(arg.c_str() + 6);   // Steam's own wrapper around every game
    p.cmdline += (k ? " " : "") + arg;
  }
  const std::string env = slurp(dir + "/environ");
  std::string lutris, title, shortcut, home;
  for (size_t i = 0; i < env.size();) {
    const char* v = env.c_str() + i;
    const auto is = [v](const char* key) { const size_t n = std::strlen(key); return std::strncmp(v, key, n) == 0 && v[n] == '=' ? v + n + 1 : nullptr; };
    if (const char* x = is("SteamAppId")) { if (std::atoi(x) > 0) p.steamApp = std::atoi(x); }
    else if (const char* y = is("SteamGameId")) shortcut = y;
    else if (const char* h = is("HEROIC_APP_NAME")) p.heroic = h;
    else if (const char* l = is("LUTRIS_GAME_UUID")) lutris = l;
    else if (const char* n = is("GAME_NAME")) title = n;
    else if (const char* w = is("WINEPREFIX")) p.prefix = w;
    else if (const char* o = is("HOME")) home = o;
    else if (const char* d = is("STEAM_COMPAT_INSTALL_PATH")) p.install = plainPath(d);
    i += std::strlen(v) + 1;
  }
  if (isWine(p)) {
    if (p.prefix.empty() && !home.empty()) p.prefix = home + "/.wine";
    while (p.prefix.size() > 1 && p.prefix.back() == '/') p.prefix.pop_back();
    char cwd[4096];
    const ssize_t n = readlink((dir + "/cwd").c_str(), cwd, sizeof cwd);
    for (auto& path : p.paths) {
      if (path.rfind("c:/", 0) == 0) path = lower(p.prefix) + "/drive_c" + path.substr(2);       // drive C: is a folder in there
      else if (path[0] != '/' && path.find(':') == std::string::npos && n > 0) path = lower(std::string(cwd, size_t(n))) + "/" + (path.rfind("./", 0) == 0 ? path.substr(2) : path);
    }
  } else p.prefix.clear();
  if (!lutris.empty()) p.title = title;                  // anyone may set GAME_NAME; Lutris sets both
  while (p.install.size() > 1 && p.install.back() == '/') p.install.pop_back();
  if (!p.heroic.empty()) p.family = "heroic " + p.heroic;
  else if (!lutris.empty()) p.family = "lutris " + lutris;
  else if (p.steamApp) p.family = "steam " + std::to_string(p.steamApp);
  else if (shortcut.size() > 6) p.family = "shortcut " + shortcut;   // a program you added to Steam yourself
  return p;
}

}  // namespace

const std::vector<Proc>& ProcScanner::scan() {
  if (uid_ < 0) uid_ = int(getuid());
  double up = 0;
  std::ifstream("/proc/uptime") >> up;
  const double hz = double(sysconf(_SC_CLK_TCK));
  std::vector<Proc> next;
  DIR* d = opendir("/proc");
  if (!d) return procs_;
  while (const dirent* e = readdir(d)) {
    const int pid = std::atoi(e->d_name);
    if (pid <= 0) continue;
    const std::string dir = std::string("/proc/") + e->d_name;
    struct stat st{};
    if (stat(dir.c_str(), &st) != 0 || int(st.st_uid) != uid_) continue;
    int parent = 0;
    const uint64_t start = startTime(dir, &parent);
    const auto old = std::find_if(procs_.begin(), procs_.end(), [&](const Proc& p) { return p.pid == pid && p.start == start; });
    // Wine writes a program's real name over its command line a moment after the start
    if (old != procs_.end() && up - double(start) / hz > 30) {
      // exec() keeps the pid and start time but changes the program
      char link[4096];
      const ssize_t n = readlink((dir + "/exe").c_str(), link, sizeof link);
      if (n <= 0 || (!old->names.empty() && old->names.front() == baseLower(std::string(link, size_t(n))))) { next.push_back(*old); next.back().parent = parent; continue; }
    }
    next.push_back(look(pid, start, dir));
    next.back().parent = parent;
  }
  closedir(d);
  procs_ = std::move(next);
  return procs_;
}

int newestPid() {
  std::ifstream f("/proc/loadavg");
  std::string skip;
  int pid = 0;
  f >> skip >> skip >> skip >> skip >> pid;
  return pid;
}

bool isLauncher(const Proc& p) {
  static const std::set<std::string> known = {"steam", "steam.exe", "steamwebhelper", "steamwebhelper.exe", "gameoverlayui", "fossilize_replay", "heroic", "legendary", "gogdl", "nile", "lutris", "bottles",
      "battle.net.exe", "battle.net launcher.exe", "agent.exe", "epicgameslauncher.exe", "epicwebhelper.exe", "eadesktop.exe", "origin.exe", "upc.exe", "ubisoftconnect.exe", "galaxyclient.exe", "riotclientservices.exe"};
  // the last name is the program itself: "wine64-preloader" comes before "agent.exe"
  return !p.names.empty() && known.count(p.names.back()) > 0;
}

bool isWinePart(const Proc& p) {
  static const std::set<std::string> known = {"services.exe", "winedevice.exe", "plugplay.exe", "svchost.exe", "explorer.exe", "rpcss.exe", "conhost.exe", "wineboot.exe", "tabtip.exe", "start.exe"};
  return isServer(p) || (!p.names.empty() && known.count(p.names.back()) > 0);
}

std::vector<int> wholeGame(const std::vector<Proc>& all, const std::vector<int>& found) {
  std::set<int> in(found.begin(), found.end());
  std::set<std::string> families;
  for (const auto& p : all) if (in.count(p.pid) && !p.family.empty()) families.insert(p.family);
  for (bool more = !in.empty(); more;) {
    more = false;
    for (const auto& p : all)
      if (!in.count(p.pid) && !isLauncher(p) && ((p.parent > 1 && in.count(p.parent)) || (!p.family.empty() && families.count(p.family)))) { in.insert(p.pid); more = true; }
  }
  std::set<std::string> folders;
  for (const auto& p : all) if (in.count(p.pid) && !isServer(p) && !p.prefix.empty()) folders.insert(p.prefix);
  for (const auto& p : all) if (isServer(p) && folders.count(p.prefix)) in.insert(p.pid);
  return {in.begin(), in.end()};
}

bool publicIPv4(const std::string& ip) {
  in_addr a{};
  if (inet_pton(AF_INET, ip.c_str(), &a) != 1) return false;
  const uint32_t v = ntohl(a.s_addr);
  const auto in = [v](uint32_t net, int bits) { return (v >> (32 - bits)) == (net >> (32 - bits)); };
  return !(in(0, 8) || in(0x0a000000, 8) || in(0x7f000000, 8) || in(0xa9fe0000, 16) || in(0xac100000, 12) ||
           in(0xc0a80000, 16) || in(0x64400000, 10) || v >= 0xe0000000);
}

std::vector<Endpoint> connections(const std::vector<int>& pids) {
  std::set<std::string> inodes;
  for (const int pid : pids) {
    const std::string dir = "/proc/" + std::to_string(pid) + "/fd";
    DIR* d = opendir(dir.c_str());
    if (!d) continue;
    while (const dirent* e = readdir(d)) {
      char link[128];
      const ssize_t n = readlink((dir + "/" + e->d_name).c_str(), link, sizeof link);
      if (n > 9 && std::strncmp(link, "socket:[", 8) == 0) inodes.insert(std::string(link + 8, size_t(n) - 9));
    }
    closedir(d);
  }
  std::vector<Endpoint> out;
  if (inodes.empty()) return out;
  for (const bool udp : {true, false}) {
    std::ifstream f(udp ? "/proc/net/udp" : "/proc/net/tcp");
    std::string line;
    std::getline(f, line);
    while (std::getline(f, line)) {
      std::istringstream in(line);
      std::string sl, local, remote, state, w[5], inode;
      in >> sl >> local >> remote >> state >> w[0] >> w[1] >> w[2] >> w[3] >> w[4] >> inode;
      if (!inodes.count(inode) || remote.size() < 13 || state != "01") continue;   // connected only
      in_addr a{uint32_t(std::strtoul(remote.substr(0, 8).c_str(), nullptr, 16))};
      char b[INET_ADDRSTRLEN] = {};
      inet_ntop(AF_INET, &a, b, sizeof b);
      Endpoint ep{b, int(std::strtoul(remote.substr(9).c_str(), nullptr, 16)), udp};
      if (publicIPv4(ep.ip) && std::find(out.begin(), out.end(), ep) == out.end()) out.push_back(ep);
    }
  }
  return out;
}

std::vector<Uplink> uplinks() {
  std::vector<Uplink> out;
  std::ifstream f("/proc/net/route");
  std::string line;
  std::getline(f, line);
  while (std::getline(f, line)) {
    std::istringstream in(line);
    std::string dev, dest, gw, flags, ref, use, metric, mask;
    in >> dev >> dest >> gw >> flags >> ref >> use >> metric >> mask;
    if (dest != "00000000" || mask != "00000000" || !(std::strtoul(flags.c_str(), nullptr, 16) & 1)) continue;
    if (std::any_of(out.begin(), out.end(), [&](const Uplink& u) { return u.device == dev; })) continue;
    Uplink u;
    u.device = dev;
    u.metric = std::atoi(metric.c_str());
    if (const in_addr a{uint32_t(std::strtoul(gw.c_str(), nullptr, 16))}; a.s_addr) {
      char b[INET_ADDRSTRLEN] = {};
      inet_ntop(AF_INET, &a, b, sizeof b);
      u.gateway = b;
    }
    struct stat st{};
    u.wireless = stat(("/sys/class/net/" + dev + "/wireless").c_str(), &st) == 0 || stat(("/sys/class/net/" + dev + "/phy80211").c_str(), &st) == 0;
    out.push_back(u);
  }
  std::stable_sort(out.begin(), out.end(), [](const Uplink& a, const Uplink& b) { return a.metric < b.metric; });
  return out;
}

}  // namespace cr
