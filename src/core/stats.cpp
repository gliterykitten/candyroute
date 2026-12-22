// SPDX-License-Identifier: GPL-3.0-or-later
#include "stats.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace cr {

void Window::add(Sample s) {
  // Probes finish out of order (a loss is only known after its timeout), so
  // keep the samples in the order they were sent.
  auto it = samples_.end();
  while (it != samples_.begin() && std::prev(it)->t > s.t) --it;
  samples_.insert(it, s);
  while (!samples_.empty() && samples_.back().t - samples_.front().t > maxAge_) samples_.pop_front();
}

Summary Window::summary(double age) const {
  Summary r;
  if (samples_.empty()) return r;
  const double from = samples_.back().t - age;
  std::vector<double> v;
  double sum = 0, diff = 0, last = -1;
  int diffs = 0;
  for (const auto& s : samples_) {
    if (s.t < from) continue;
    ++r.sent;
    if (s.rtt < 0) continue;
    v.push_back(s.rtt);
    sum += s.rtt;
    if (last >= 0) { diff += std::fabs(s.rtt - last); ++diffs; }
    last = s.rtt;
  }
  r.received = int(v.size());
  r.lossPct = r.sent ? 100.0 * (r.sent - r.received) / r.sent : 0;
  if (v.empty()) return r;
  std::sort(v.begin(), v.end());
  const size_t n = v.size();
  r.median = n % 2 ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2;
  r.mean = sum / double(n);
  r.min = v.front();
  r.max = v.back();
  r.p95 = v[size_t(std::ceil(0.95 * double(n))) - 1];
  if (diffs) r.jitter = diff / diffs;
  return r;
}

double Window::silentFor(double now) const {
  if (samples_.empty()) return 0;
  double firstLost = -1;
  for (auto it = samples_.rbegin(); it != samples_.rend() && it->rtt < 0; ++it) firstLost = it->t;
  return firstLost < 0 ? 0 : std::max(0.0, now - firstLost);
}

double cost(const Summary& s) {
  if (!s.usable()) return std::numeric_limits<double>::infinity();
  return s.median + 2 * (std::isnan(s.jitter) ? 0 : s.jitter) + 6 * s.lossPct;
}

int stability(const Summary& s) {
  if (s.sent < 5) return -1;
  if (!s.usable()) return 0;
  const double jitter = std::isnan(s.jitter) ? 0 : s.jitter;
  const double bad = std::min(40.0, jitter * 2) + std::min(50.0, s.lossPct * 8) + std::min(20.0, (s.p95 - s.median) * 0.4);
  return int(std::lround(std::clamp(100.0 - bad, 0.0, 100.0)));
}

}  // namespace cr
