// SPDX-License-Identifier: GPL-3.0-or-later
// What the kernel says about running programs, their connections and this
// computer's internet links. Read-only, no root.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace cr {

struct Proc {
  int pid = 0;
  uint64_t start = 0;            // with pid, names one process for good
  std::vector<std::string> names;   // lower case: the executable, and any .exe on the command line
  std::string cmdline;
  int steamApp = 0;              // SteamAppId from its environment, 0 if none
};

/// Keeps what it learned about each process, so a scan only opens new ones.
class ProcScanner {
 public:
  const std::vector<Proc>& scan();
 private:
  std::vector<Proc> procs_;
  int uid_ = -1;
};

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
