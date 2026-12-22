// SPDX-License-Identifier: GPL-3.0-or-later
// Turns raw probe results into the numbers the app shows. Nothing here
// invents a value: with no replies, every latency field stays NaN.
#pragma once
#include <deque>
#include <limits>

namespace cr {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

struct Sample {
  double t = 0;      // seconds, monotonic clock
  double rtt = -1;   // milliseconds; negative means the probe was lost
};

struct Summary {
  int sent = 0;
  int received = 0;
  double lossPct = 0;
  double median = kNaN;
  double mean = kNaN;
  double min = kNaN;
  double max = kNaN;
  double p95 = kNaN;
  double jitter = kNaN;   // mean absolute difference between consecutive replies
  bool usable() const { return received >= 3; }
};

/// The samples of one route: the last `maxAge` seconds of them.
class Window {
 public:
  explicit Window(double maxAge = 60) : maxAge_(maxAge) {}
  void add(Sample s);
  void clear() { samples_.clear(); }
  void setMaxAge(double s) { maxAge_ = s; }
  /// Summary of the samples no older than `age` seconds before the newest one.
  Summary summary(double age = 1e9) const;
  /// Seconds without a single reply, at time `now`; 0 while replies arrive.
  double silentFor(double now) const;
  const std::deque<Sample>& samples() const { return samples_; }

 private:
  std::deque<Sample> samples_;
  double maxAge_;
};

/// How much a connection "costs" a player, in equivalent milliseconds:
/// median + 2 x jitter + 6 ms for each percent lost. Lower is better.
/// Infinite with fewer than three replies.
double cost(const Summary& s);

/// 0 (unusable) to 100 (rock solid): jitter, loss and spikes, not distance.
/// Returns -1 when there is too little data to say.
int stability(const Summary& s);

}  // namespace cr
