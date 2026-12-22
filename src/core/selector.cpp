// SPDX-License-Identifier: GPL-3.0-or-later
#include "selector.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace cr {
namespace {

std::string ms(double v) {
  char b[32];
  std::snprintf(b, sizeof b, "%.1f ms", v);
  return b;
}

const RouteView* find(const std::vector<RouteView>& routes, int slot) {
  for (const auto& r : routes)
    if (r.slot == slot) return &r;
  return nullptr;
}

const RouteView* best(const std::vector<RouteView>& routes, int except) {
  const RouteView* b = nullptr;
  for (const auto& r : routes)
    if (r.slot != except && std::isfinite(cost(r.recent)) && (!b || cost(r.recent) < cost(b->recent))) b = &r;
  return b;
}

std::string compare(const RouteView& a, const RouteView& b) {
  char loss[64];
  std::snprintf(loss, sizeof loss, ", loss %.1f%% vs %.1f%%", a.recent.lossPct, b.recent.lossPct);
  return "ping " + ms(a.recent.median) + " vs " + ms(b.recent.median) + ", jitter " +
         ms(std::isnan(a.recent.jitter) ? 0 : a.recent.jitter) + " vs " +
         ms(std::isnan(b.recent.jitter) ? 0 : b.recent.jitter) + loss;
}

}  // namespace

bool Selector::clearlyBetter(const Summary& candidate, const Summary& current) const {
  // One lost packet is chance, not evidence: the advantage has to be there without it.
  Summary seen = current;
  if (const int lost = seen.sent - seen.received; lost > 0) seen.lossPct = 100.0 * (lost - 1) / seen.sent;
  const double a = cost(candidate), b = cost(seen);
  if (!std::isfinite(a)) return false;
  if (!std::isfinite(b)) return true;
  return b - a >= std::max(cfg_.minGainMs, b * cfg_.minGainPct / 100);
}

Decision Selector::choose(const std::vector<RouteView>& routes) const {
  const RouteView* direct = find(routes, kDirect);
  const RouteView* other = best(routes, kDirect);
  if (!other) return {kDirect, routes.size() > 1 ? "No other route answered, so the direct connection stays." : "There is no other route to compare with.", false};
  if (!direct || !std::isfinite(cost(direct->recent)))
    return {other->slot, other->name + " answers and the direct connection does not.", false};
  if (clearlyBetter(other->recent, direct->recent))
    return {other->slot, other->name + " measured better than direct: " + compare(*other, *direct) + ".", false};
  return {kDirect, "Direct is already the best choice. Closest was " + other->name + ": " + compare(*other, *direct) + ".", false};
}

std::optional<Decision> Selector::evaluate(double now, int active, const std::vector<RouteView>& routes) {
  const RouteView* cur = find(routes, active);
  const RouteView* cand = best(routes, active);
  if (!cur || !cand) return std::nullopt;

  // Dead: leave at once, if somewhere that answers right now exists.
  if (cur->silentFor >= cfg_.deadSec) {
    const RouteView* alive = nullptr;
    for (const auto& r : routes)
      if (r.slot != active && r.silentFor < 1.5 && std::isfinite(cost(r.recent)) &&
          (!alive || cost(r.recent) < cost(alive->recent))) alive = &r;
    if (alive) {
      char b[48];
      std::snprintf(b, sizeof b, " stopped answering %.0f s ago.", cur->silentFor);
      return Decision{alive->slot, cur->name + b, true};
    }
    return std::nullopt;
  }

  // Better: only when it lasts, and not right after another switch.
  for (const auto& r : routes) {
    if (r.slot == active) { betterSince_.erase(r.slot); continue; }
    if (r.silentFor < cfg_.deadSec && clearlyBetter(r.recent, cur->recent)) betterSince_.try_emplace(r.slot, now);
    else betterSince_.erase(r.slot);
  }
  if (now - lastSwitch_ < cfg_.cooldownSec) return std::nullopt;
  const auto since = betterSince_.find(cand->slot);
  if (since == betterSince_.end() || now - since->second < cfg_.holdSec) return std::nullopt;
  char b[48];
  std::snprintf(b, sizeof b, " has been better for %.0f s: ", now - since->second);
  return Decision{cand->slot, cand->name + b + compare(*cand, *cur) + ".", false};
}

}  // namespace cr
