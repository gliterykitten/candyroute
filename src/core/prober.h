// SPDX-License-Identifier: GPL-3.0-or-later
// Measures round trips, for real, on one thread. ICMP echo (unprivileged
// "ping sockets") timed with the kernel's receive timestamps, or a TCP
// handshake timed by the kernel's own RTT estimate. Every probe can be tied
// to a network interface, which is how routes are compared side by side.
#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace cr {

enum class Method { Icmp, Tcp };

struct ProbeSpec {
  int key = 0;            // comes back with every result
  std::string device;     // "" = the normal route
  std::string ip;         // IPv4 or IPv6, already resolved
  Method method = Method::Icmp;
  int port = 443;         // for TCP
  double interval = 1;    // seconds
  bool operator==(const ProbeSpec&) const = default;
};

struct ProbeResult {
  int key = 0;
  double t = 0;        // when it was sent (monotonic seconds)
  double rtt = -1;     // milliseconds, negative: lost
  std::string error;   // why it was lost, when the system said so
};

double monotonicNow();

class Prober {
 public:
  using Callback = std::function<void(const ProbeResult&)>;   // called on the probe thread
  explicit Prober(Callback cb);
  ~Prober();
  Prober(const Prober&) = delete;
  Prober& operator=(const Prober&) = delete;

  /// Replaces the set of probes. Probes that stay the same are not disturbed.
  /// The thread exists only while there is something to measure.
  void set(std::vector<ProbeSpec> specs);

 private:
  struct Impl;
  std::unique_ptr<Impl> d_;
};

/// Sends `count` probes per spec and waits for the answers (tests, CLI).
std::vector<ProbeResult> probeOnce(std::vector<ProbeSpec> specs, int count);

/// Resolves a host name or address; empty when it can't be.
std::vector<std::string> resolve(const std::string& host, bool v4only = false);

}  // namespace cr
