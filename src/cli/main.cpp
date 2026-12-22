// SPDX-License-Identifier: GPL-3.0-or-later
// candyroute-bench: measures one server over several paths at the same time,
// so a claim such as "this route is better" can be checked by anyone. --via
// takes any network interface: a CandyRoute route, a VPN, a second line.
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "core/prober.h"
#include "core/stats.h"
#include "core/trace.h"

static volatile std::sig_atomic_t gStop = 0;

static int usage() {
  std::fprintf(stderr,
               "candyroute-bench <server> [--via <interface>]... [--seconds 30] [--rate 5] [--tcp <port>] [--csv <file>]\n"
               "candyroute-bench <server> --trace [--via <interface>]\n\n"
               "Measures ping, jitter and loss over the normal connection and every --via\n"
               "interface, taking turns, and prints one line for each.\n");
  return 2;
}

int main(int argc, char** argv) {
  std::string host, csv;
  std::vector<std::string> via{""};
  double seconds = 30, rate = 5;
  int tcp = 0;
  bool trace = false;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    const auto next = [&] { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--via") via.emplace_back(next());
    else if (a == "--seconds") seconds = std::atof(next());
    else if (a == "--rate") rate = std::atof(next());
    else if (a == "--tcp") tcp = std::atoi(next());
    else if (a == "--csv") csv = next();
    else if (a == "--trace") trace = true;
    else if (host.empty() && a[0] != '-') host = a;
    else return usage();
  }
  if (host.empty() || !(seconds > 0) || !(rate > 0 && rate <= 50) || tcp < 0 || tcp > 65535) return usage();
  const auto ips = cr::resolve(host, trace);
  if (ips.empty()) { std::fprintf(stderr, "%s could not be found.\n", host.c_str()); return 1; }

  if (trace) {
    std::string error;
    for (const auto& h : cr::trace(ips[0], via.back(), 30, 3, &error)) {
      if (h.best() < 0) std::printf("%2d  *\n", h.ttl);
      else std::printf("%2d  %-15s  %.1f ms\n", h.ttl, h.ip.c_str(), h.best());
    }
    if (!error.empty()) { std::fprintf(stderr, "%s\n", error.c_str()); return 1; }
    return 0;
  }

  std::FILE* out = csv.empty() ? nullptr : std::fopen(csv.c_str(), "w");
  if (!csv.empty() && !out) { std::perror(csv.c_str()); return 1; }
  if (out) std::fprintf(out, "seconds,path,rtt_ms\n");
  std::vector<cr::Window> windows(via.size(), cr::Window(1e9));
  std::vector<std::string> errors(via.size());
  std::mutex m;
  std::signal(SIGINT, [](int) { gStop = 1; });
  const double start = cr::monotonicNow();
  {
    cr::Prober p([&](const cr::ProbeResult& r) {
      std::lock_guard lk(m);
      windows[size_t(r.key)].add({r.t, r.rtt});
      if (!r.error.empty()) errors[size_t(r.key)] = r.error;
      if (out) std::fprintf(out, r.rtt < 0 ? "%.3f,%s,lost\n" : "%.3f,%s,%.3f\n", r.t - start, via[size_t(r.key)].empty() ? "direct" : via[size_t(r.key)].c_str(), r.rtt);
    });
    std::vector<cr::ProbeSpec> specs;
    for (size_t i = 0; i < via.size(); ++i) specs.push_back({int(i), via[i], ips[0], tcp ? cr::Method::Tcp : cr::Method::Icmp, tcp, 1 / rate});
    p.set(specs);
    while (!gStop && cr::monotonicNow() - start < seconds) std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
  if (out) std::fclose(out);
  std::printf("%-16s %9s %9s %9s %8s %9s %7s\n", "path", "ping ms", "p95 ms", "jitter", "loss", "stability", "probes");
  for (size_t i = 0; i < via.size(); ++i) {
    const auto s = windows[i].summary();
    const char* name = via[i].empty() ? "direct" : via[i].c_str();
    if (!s.received) { std::printf("%-16s no answer%s%s\n", name, errors[i].empty() ? "" : ": ", errors[i].c_str()); continue; }
    std::printf("%-16s %9.2f %9.2f %9.2f %7.1f%% %9d %7d\n", name, s.median, s.p95, std::isnan(s.jitter) ? 0 : s.jitter, s.lossPct, cr::stability(s), s.sent);
  }
  return 0;
}
