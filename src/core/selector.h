// SPDX-License-Identifier: GPL-3.0-or-later
// Decides which route a game should use. Pure logic, no I/O: it is fed
// measurements and answers with a decision and the reason for it.
#pragma once
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "stats.h"

namespace cr {

constexpr int kDirect = 0;   // slot 0 is always the normal connection

struct RouteView {
  int slot = kDirect;
  std::string name;
  Summary recent;
  double silentFor = 0;   // seconds without any reply
};

struct Decision {
  int slot = kDirect;
  std::string reason;
  bool failover = false;   // the old route is dead, so move open connections too
};

struct SelectorConfig {
  double minGainMs = 5;      // a new route must be at least this much better ...
  double minGainPct = 8;     // ... and this many percent better
  double holdSec = 15;       // for this long without a break
  double cooldownSec = 60;   // and this long after the last switch
  double deadSec = 4;        // no replies for this long: the route is dead
};

class Selector {
 public:
  explicit Selector(SelectorConfig c = {}) : cfg_(c) {}
  void setConfig(const SelectorConfig& c) { cfg_ = c; }

  /// First choice, after the comparison. Stays on direct unless another route
  /// is clearly better: a tie is never a reason to add a hop.
  Decision choose(const std::vector<RouteView>& routes) const;

  /// Called regularly while a game runs. Returns a decision only when the
  /// route should change now.
  std::optional<Decision> evaluate(double now, int active, const std::vector<RouteView>& routes);

  /// Tells the selector a switch happened (also one made by hand).
  void switched(double now) { lastSwitch_ = now; betterSince_.clear(); }

  bool clearlyBetter(const Summary& candidate, const Summary& current) const;

 private:
  SelectorConfig cfg_;
  double lastSwitch_ = -1e9;
  std::map<int, double> betterSince_;
};

}  // namespace cr
