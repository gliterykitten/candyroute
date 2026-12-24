// SPDX-License-Identifier: GPL-3.0-or-later
// What the kernel says about running programs, their connections and this
// computer's internet links. Read-only, no root.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace cr {

struct Proc {
  int pid = 0, parent = 0;
  uint64_t start = 0;            // with pid, names one process for good
  std::vector<std::string> names;   // lower case: the executable, and any .exe on the command line
  std::string cmdline;
  std::vector<std::string> paths;   // where those programs are, "/" between folders, lower case
  int steamApp = 0;              // the Steam game it was started as, 0 if none
  std::string heroic, title;     // Heroic's name for the game, the title Lutris gives it
  std::string install;           // the game's folder, if its launcher says so; lower case
  std::string prefix;            // Wine's folder, if it is a Windows program or Wine itself
  std::string family;            // the same for everything one launch started, "" if unknown
};

/// Keeps what it learned about each process, so a scan only opens new ones.
class ProcScanner {
 public:
  const std::vector<Proc>& scan();
 private:
  std::vector<Proc> procs_;
  int uid_ = -1;
};

/// The number of the newest process. Cheap to ask: it changes whenever anything starts.
int newestPid();

/// A store or launcher: it may start a game, but is never part of one.
bool isLauncher(const Proc& p);

/// A part of Wine itself. It belongs to the game it runs for, but says nothing
/// about whether the game is still there.
bool isWinePart(const Proc& p);

/// Those processes and everything that belongs to them: what they started, and
/// what the same launch started. Wine's programs aren't each other's children,
/// so the parent alone doesn't tell. Their connections are opened by the
/// wineserver of their folder, so that one belongs to them too.
std::vector<int> wholeGame(const std::vector<Proc>& all, const std::vector<int>& found);

struct Endpoint {
  std::string ip;
  int port = 0;
  bool udp = false;
  bool operator==(const Endpoint&) const = default;
};
/// Public IPv4 addresses these processes are connected to. UDP sockets that
/// never call connect() don't show here; the helper sees those.
std::vector<Endpoint> connections(const std::vector<int>& pids);

struct Uplink {
  std::string device, gateway;   // gateway "" for point-to-point links
  int metric = 0;
  bool wireless = false;
};
/// Interfaces with a default IPv4 route, the one in use first.
std::vector<Uplink> uplinks();

bool publicIPv4(const std::string& ip);

}  // namespace cr
