// SPDX-License-Identifier: GPL-3.0-or-later
#include "prober.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <net/if.h>
#include <netdb.h>
#include <netinet/icmp6.h>
#include <netinet/in.h>
#include <netinet/ip_icmp.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <map>
#include <mutex>
#include <thread>

namespace cr {
namespace {

constexpr double kTimeout = 1.5;   // a reply later than this is no use to a game
constexpr double kTcpTimeout = 0.95;   // after 1 s the kernel quietly tries again, and one lost packet would look like a ping of 1000 ms

double clockNow(clockid_t c) {
  timespec ts{};
  clock_gettime(c, &ts);
  return double(ts.tv_sec) + double(ts.tv_nsec) / 1e9;
}

struct Addr {
  sockaddr_storage ss{};
  socklen_t len = 0;
  int family = 0;
};

bool parseAddr(const std::string& ip, int port, Addr& a) {
  auto* v4 = reinterpret_cast<sockaddr_in*>(&a.ss);
  auto* v6 = reinterpret_cast<sockaddr_in6*>(&a.ss);
  if (inet_pton(AF_INET, ip.c_str(), &v4->sin_addr) == 1) {
    v4->sin_family = AF_INET; v4->sin_port = htons(uint16_t(port));
    a.len = sizeof *v4; a.family = AF_INET;
    return true;
  }
  if (inet_pton(AF_INET6, ip.c_str(), &v6->sin6_addr) == 1) {
    v6->sin6_family = AF_INET6; v6->sin6_port = htons(uint16_t(port));
    a.len = sizeof *v6; a.family = AF_INET6;
    return true;
  }
  return false;
}

bool bindDevice(int fd, const std::string& dev) {
  return dev.empty() || setsockopt(fd, SOL_SOCKET, SO_BINDTODEVICE, dev.c_str(), socklen_t(dev.size() + 1)) == 0;
}

struct Pending {
  double sentMono;
  double sentReal;   // compared with the kernel's receive timestamp
  int fd = -1;       // TCP: the socket of this attempt
};

struct Probe {
  ProbeSpec spec;
  Addr addr;
  int fd = -1;         // ICMP socket
  uint16_t seq = 0;
  double next = 0;
  std::map<uint16_t, Pending> pending;

  ~Probe() { close(); }
  void close() {
    if (fd >= 0) ::close(fd);
    fd = -1;
    for (auto& [s, p] : pending) if (p.fd >= 0) ::close(p.fd);
    pending.clear();
  }
};

}  // namespace

double monotonicNow() { return clockNow(CLOCK_MONOTONIC); }

struct Prober::Impl {
  Callback cb;
  std::mutex m;
  std::vector<ProbeSpec> wanted;
  bool changed = false, quit = false;
  int wake = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
  std::thread th;

  void lost(Probe& p, double t, std::string why) { cb({p.spec.key, t, -1, std::move(why)}); }

  std::string openIcmp(Probe& p) {
    p.fd = socket(p.addr.family, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK,
                  p.addr.family == AF_INET ? int(IPPROTO_ICMP) : int(IPPROTO_ICMPV6));
    if (p.fd < 0)
      return errno == EACCES || errno == EPERM ? "This system does not allow ping (see net.ipv4.ping_group_range)." : std::strerror(errno);
    if (!bindDevice(p.fd, p.spec.device)) {
      const std::string e = std::strerror(errno);
      ::close(p.fd); p.fd = -1;
      return e;
    }
    const int on = 1;
    setsockopt(p.fd, SOL_SOCKET, SO_TIMESTAMPNS, &on, sizeof on);
    return {};
  }

  void sendIcmp(Probe& p, double now) {
    if (p.fd < 0)
      if (const auto e = openIcmp(p); !e.empty()) return lost(p, now, e);
    uint8_t pkt[8 + 24] = {};
    const uint16_t seq = ++p.seq;
    if (p.addr.family == AF_INET) {
      auto* h = reinterpret_cast<icmphdr*>(pkt);
      h->type = ICMP_ECHO; h->un.echo.sequence = htons(seq);   // the kernel fills in id and checksum
    } else {
      auto* h = reinterpret_cast<icmp6_hdr*>(pkt);
      h->icmp6_type = ICMP6_ECHO_REQUEST; h->icmp6_seq = htons(seq);
    }
    Pending pd{monotonicNow(), clockNow(CLOCK_REALTIME)};
    if (sendto(p.fd, pkt, sizeof pkt, 0, reinterpret_cast<sockaddr*>(&p.addr.ss), p.addr.len) < 0) {
      const std::string e = std::strerror(errno);
      if (errno == ENODEV || errno == EBADF) { ::close(p.fd); p.fd = -1; }
      return lost(p, now, e);
    }
    p.pending[seq] = pd;
  }

  void recvIcmp(Probe& p) {
    for (;;) {
      uint8_t buf[512];
      char ctrl[256];
      iovec iov{buf, sizeof buf};
      msghdr mh{};
      mh.msg_iov = &iov; mh.msg_iovlen = 1; mh.msg_control = ctrl; mh.msg_controllen = sizeof ctrl;
      const ssize_t n = recvmsg(p.fd, &mh, 0);
      if (n < 0) {
        if (errno == EAGAIN || errno == EINTR) return;
        if (errno == ENODEV || errno == EBADF) { ::close(p.fd); p.fd = -1; return; }
        continue;   // a pending socket error such as EHOSTUNREACH: read past it
      }
      if (n < 8) continue;
      const bool v4 = p.addr.family == AF_INET;
      if (v4 ? buf[0] != ICMP_ECHOREPLY : buf[0] != ICMP6_ECHO_REPLY) continue;
      const uint16_t seq = uint16_t(buf[6] << 8 | buf[7]);
      const auto it = p.pending.find(seq);
      if (it == p.pending.end()) continue;   // late or duplicate
      double rx = clockNow(CLOCK_REALTIME);
      for (cmsghdr* c = CMSG_FIRSTHDR(&mh); c; c = CMSG_NXTHDR(&mh, c))
        if (c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_TIMESTAMPNS) {
          timespec ts;
          std::memcpy(&ts, CMSG_DATA(c), sizeof ts);
          rx = double(ts.tv_sec) + double(ts.tv_nsec) / 1e9;
        }
      double rtt = (rx - it->second.sentReal) * 1000;
      const double mono = (monotonicNow() - it->second.sentMono) * 1000;
      if (rtt < 0 || rtt > mono + 1) rtt = mono;   // the wall clock was stepped meanwhile
      const double t = it->second.sentMono;
      p.pending.erase(it);
      cb({p.spec.key, t, rtt, {}});
    }
  }

  void sendTcp(Probe& p, double now) {
    const int fd = socket(p.addr.family, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (fd < 0) return lost(p, now, std::strerror(errno));
    if (!bindDevice(fd, p.spec.device)) { const std::string e = std::strerror(errno); ::close(fd); return lost(p, now, e); }
    const linger lg{1, 0};   // leave nothing in TIME_WAIT
    setsockopt(fd, SOL_SOCKET, SO_LINGER, &lg, sizeof lg);
    const uint16_t seq = ++p.seq;
    Pending pd{monotonicNow(), 0, fd};
    const int r = connect(fd, reinterpret_cast<sockaddr*>(&p.addr.ss), p.addr.len);
    if (r < 0 && errno != EINPROGRESS) { const std::string e = std::strerror(errno); ::close(fd); return lost(p, now, e); }
    p.pending[seq] = pd;
  }

  // True when the attempt is over.
  bool finishTcp(Probe& p, const Pending& pd) {
    const double wall = (monotonicNow() - pd.sentMono) * 1000;
    int err = 0;
    socklen_t len = sizeof err;
    getsockopt(pd.fd, SOL_SOCKET, SO_ERROR, &err, &len);
    if (err && err != ECONNREFUSED) { lost(p, pd.sentMono, std::strerror(err)); return true; }
    double rtt = wall;   // a refused port still proves the round trip
    if (!err) {
      tcp_info ti{};
      len = sizeof ti;
      if (getsockopt(pd.fd, IPPROTO_TCP, TCP_INFO, &ti, &len) == 0 && ti.tcpi_rtt > 0 && ti.tcpi_total_retrans == 0)
        rtt = std::min(wall, ti.tcpi_rtt / 1000.0);
    }
    cb({p.spec.key, pd.sentMono, rtt, {}});
    return true;
  }

  void run() {
    std::vector<std::unique_ptr<Probe>> probes;
    std::vector<pollfd> fds;
    struct Ref { Probe* p; uint16_t seq; bool tcp; };
    std::vector<Ref> refs;
    for (;;) {
      {
        std::lock_guard lk(m);
        if (quit) return;
        if (changed) {
          changed = false;
          std::vector<std::unique_ptr<Probe>> next;
          for (size_t i = 0; i < wanted.size(); ++i) {
            auto same = std::find_if(probes.begin(), probes.end(), [&](const auto& p) { return p && p->spec == wanted[i]; });
            if (same != probes.end()) { next.push_back(std::move(*same)); continue; }
            auto p = std::make_unique<Probe>();
            p->spec = wanted[i];
            p->next = monotonicNow() + 0.003 * double(i);   // side by side, but not on top of each other
            if (!parseAddr(p->spec.ip, p->spec.method == Method::Tcp ? p->spec.port : 0, p->addr)) {
              lost(*p, monotonicNow(), "Not an IP address.");
              continue;
            }
            next.push_back(std::move(p));
          }
          probes = std::move(next);
        }
      }

      double now = monotonicNow(), until = now + 3600;
      for (auto& p : probes) {
        if (now >= p->next) {
          p->spec.method == Method::Icmp ? sendIcmp(*p, now) : sendTcp(*p, now);
          p->next = std::max(p->next + p->spec.interval, now + p->spec.interval / 2);
        }
        until = std::min(until, p->next);
        for (auto it = p->pending.begin(); it != p->pending.end();) {
          const double limit = it->second.fd >= 0 ? kTcpTimeout : kTimeout;
          if (now - it->second.sentMono >= limit) {
            if (it->second.fd >= 0) ::close(it->second.fd);
            const double t = it->second.sentMono;
            it = p->pending.erase(it);
            lost(*p, t, {});
          } else {
            until = std::min(until, it->second.sentMono + limit);
            ++it;
          }
        }
      }

      fds.assign(1, {wake, POLLIN, 0});
      refs.assign(1, {nullptr, 0, false});
      for (auto& p : probes) {
        if (p->fd >= 0) { fds.push_back({p->fd, POLLIN, 0}); refs.push_back({p.get(), 0, false}); }
        for (auto& [seq, pd] : p->pending)
          if (pd.fd >= 0) { fds.push_back({pd.fd, POLLOUT, 0}); refs.push_back({p.get(), seq, true}); }
      }
      const int wait = int(std::ceil(std::max(0.0, until - monotonicNow()) * 1000));
      if (poll(fds.data(), nfds_t(fds.size()), wait) <= 0) continue;
      if (fds[0].revents) { uint64_t v; [[maybe_unused]] auto r = read(wake, &v, sizeof v); }
      for (size_t i = 1; i < fds.size(); ++i) {
        if (!fds[i].revents) continue;
        Probe& p = *refs[i].p;
        if (!refs[i].tcp) { recvIcmp(p); continue; }
        const auto it = p.pending.find(refs[i].seq);
        if (it != p.pending.end() && finishTcp(p, it->second)) { ::close(it->second.fd); p.pending.erase(it); }
      }
    }
  }

  void poke() { const uint64_t v = 1; [[maybe_unused]] auto r = write(wake, &v, sizeof v); }
  void stop() {
    if (!th.joinable()) return;
    { std::lock_guard lk(m); quit = true; }
    poke();
    th.join();
    quit = false;
  }
};

Prober::Prober(Callback cb) : d_(std::make_unique<Impl>()) { d_->cb = std::move(cb); }
Prober::~Prober() { d_->stop(); ::close(d_->wake); }

void Prober::set(std::vector<ProbeSpec> specs) {
  if (specs.empty()) { d_->stop(); d_->wanted.clear(); return; }
  {
    std::lock_guard lk(d_->m);
    d_->wanted = std::move(specs);
    d_->changed = true;
  }
  if (!d_->th.joinable()) d_->th = std::thread([this] { d_->run(); });
  d_->poke();
}

std::vector<ProbeResult> probeOnce(std::vector<ProbeSpec> specs, int count) {
  std::mutex m;
  std::condition_variable cv;
  std::vector<ProbeResult> out;
  std::map<int, int> got;
  for (const auto& s : specs) got[s.key] = 0;
  const auto done = [&] { return std::all_of(got.begin(), got.end(), [&](auto& g) { return g.second >= count; }); };
  Prober p([&](const ProbeResult& r) {
    std::lock_guard lk(m);
    if (got[r.key] >= count) return;
    ++got[r.key];
    out.push_back(r);
    cv.notify_all();
  });
  p.set(std::move(specs));
  { std::unique_lock lk(m); cv.wait(lk, done); }
  p.set({});
  return out;
}

std::vector<std::string> resolve(const std::string& host, bool v4only) {
  addrinfo hints{}, *res = nullptr;
  hints.ai_socktype = SOCK_DGRAM;
  hints.ai_family = v4only ? AF_INET : AF_UNSPEC;
  std::vector<std::string> out;
  if (host.empty() || getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0) return out;
  for (auto* a = res; a; a = a->ai_next) {
    char b[INET6_ADDRSTRLEN] = {};
    const void* src = a->ai_family == AF_INET ? static_cast<const void*>(&reinterpret_cast<sockaddr_in*>(a->ai_addr)->sin_addr)
                                              : static_cast<const void*>(&reinterpret_cast<sockaddr_in6*>(a->ai_addr)->sin6_addr);
    if (inet_ntop(a->ai_family, src, b, sizeof b) && std::find(out.begin(), out.end(), b) == out.end()) out.emplace_back(b);
  }
  freeaddrinfo(res);
  return out;
}

}  // namespace cr
