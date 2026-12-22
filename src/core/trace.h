// SPDX-License-Identifier: GPL-3.0-or-later
// Route discovery: the routers between here and a server, without root.
#pragma once
#include <functional>
#include <string>
#include <vector>

namespace cr {

struct Hop {
  int ttl = 0;
  std::string ip;              // "" when nothing answered at this distance
  std::vector<double> rtts;    // milliseconds, one per answered probe
  int sent = 0;
  bool target = false;         // this is the server itself
  double best() const;         // -1 when silent
};

/// IPv4 only. Sends `rounds` probes to every distance up to `maxTtl`; takes
/// about one second per round. Returns hops up to the server, or up to the
/// last one that answered.
std::vector<Hop> trace(const std::string& ip, const std::string& device = {}, int maxTtl = 30, int rounds = 3,
                       std::string* error = nullptr);

}  // namespace cr
