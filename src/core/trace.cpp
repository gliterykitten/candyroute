// SPDX-License-Identifier: GPL-3.0-or-later
#include "trace.h"

#include <arpa/inet.h>
#include <errno.h>
#include <linux/errqueue.h>
#include <netinet/in.h>
#include <netinet/ip_icmp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstring>

#include "prober.h"

namespace cr {

double Hop::best() const { return rtts.empty() ? -1 : *std::min_element(rtts.begin(), rtts.end()); }

std::vector<Hop> trace(const std::string& ip, const std::string& device, int maxTtl, int rounds, std::string* error) {
  sockaddr_in to{};
  to.sin_family = AF_INET;
  const auto fail = [&](const std::string& why) { if (error) *error = why; return std::vector<Hop>{}; };
  if (inet_pton(AF_INET, ip.c_str(), &to.sin_addr) != 1) return fail("Route discovery needs an IPv4 address.");

  struct Fds { std::vector<pollfd> v; ~Fds() { for (auto& f : v) ::close(f.fd); } } fds;
  std::vector<Hop> hops;
  for (int ttl = 1; ttl <= maxTtl; ++ttl) {   // one socket per distance, so answers can't be mixed up
    const int fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, IPPROTO_ICMP);
    if (fd < 0) return fail(errno == EACCES || errno == EPERM ? "This system does not allow ping (see net.ipv4.ping_group_range)." : std::strerror(errno));
    fds.v.push_back({fd, POLLIN, 0});
    const int on = 1;
    setsockopt(fd, IPPROTO_IP, IP_TTL, &ttl, sizeof ttl);
    setsockopt(fd, IPPROTO_IP, IP_RECVERR, &on, sizeof on);
    if (!device.empty() && setsockopt(fd, SOL_SOCKET, SO_BINDTODEVICE, device.c_str(), socklen_t(device.size() + 1)) < 0)
      return fail(device + ": " + std::strerror(errno));
    Hop h; h.ttl = ttl;
    hops.push_back(h);
  }

  int last = maxTtl;   // no need to probe past the server
  std::string sendError;
  for (int round = 0; round < rounds; ++round) {
    std::vector<double> sent(hops.size(), -1);
    int waiting = 0;
    for (int i = 0; i < last; ++i) {
      uint8_t pkt[8 + 24] = {};
      auto* h = reinterpret_cast<icmphdr*>(pkt);
      h->type = ICMP_ECHO; h->un.echo.sequence = htons(uint16_t(round + 1));
      sent[size_t(i)] = monotonicNow();
      ++hops[size_t(i)].sent;
      if (sendto(fds.v[size_t(i)].fd, pkt, sizeof pkt, 0, reinterpret_cast<sockaddr*>(&to), sizeof to) < 0) { sendError = std::strerror(errno); sent[size_t(i)] = -1; }
      else ++waiting;
    }
    const double end = monotonicNow() + 1.0;
    while (waiting > 0) {
      const double left = end - monotonicNow();
      if (left <= 0 || poll(fds.v.data(), nfds_t(last), int(std::ceil(left * 1000))) <= 0) break;
      for (int i = 0; i < last; ++i) {
        if (!fds.v[size_t(i)].revents) continue;
        const double now = monotonicNow();
        Hop& hop = hops[size_t(i)];
        for (const bool errq : {true, false}) {
          for (;;) {
            uint8_t buf[512]; char ctrl[512]; sockaddr_in from{};
            iovec iov{buf, sizeof buf};
            msghdr mh{};
            mh.msg_name = &from; mh.msg_namelen = sizeof from;
            mh.msg_iov = &iov; mh.msg_iovlen = 1; mh.msg_control = ctrl; mh.msg_controllen = sizeof ctrl;
            const ssize_t n = recvmsg(fds.v[size_t(i)].fd, &mh, errq ? MSG_ERRQUEUE : 0);
            if (n < 0) { if (errno == EAGAIN || errq) break; continue; }
            if (n < 8 || (uint16_t(buf[6] << 8 | buf[7])) != round + 1 || sent[size_t(i)] < 0) continue;
            in_addr who{};
            bool ok = false, isTarget = false;
            if (errq) {
              for (cmsghdr* c = CMSG_FIRSTHDR(&mh); c; c = CMSG_NXTHDR(&mh, c))
                if (c->cmsg_level == IPPROTO_IP && c->cmsg_type == IP_RECVERR) {
                  auto* ee = reinterpret_cast<sock_extended_err*>(CMSG_DATA(c));
                  if (ee->ee_origin == SO_EE_ORIGIN_ICMP) { who = reinterpret_cast<sockaddr_in*>(SO_EE_OFFENDER(ee))->sin_addr; ok = true; }
                }
            } else if (buf[0] == ICMP_ECHOREPLY) { who = from.sin_addr; ok = isTarget = true; }
            if (!ok) continue;
            char name[INET_ADDRSTRLEN];
            inet_ntop(AF_INET, &who, name, sizeof name);
            if (hop.ip.empty()) hop.ip = name;
            hop.rtts.push_back((now - sent[size_t(i)]) * 1000);
            hop.target = hop.target || isTarget;
            sent[size_t(i)] = -1;
            --waiting;
          }
        }
      }
      // Everything up to the server has answered: no reason to wait longer.
      for (int i = 0; i < last; ++i) if (hops[size_t(i)].target) { last = i + 1; break; }
      if (std::none_of(sent.begin(), sent.begin() + last, [](double s) { return s >= 0; })) break;
    }
  }
  while (!hops.empty() && (int(hops.size()) > last || hops.back().ip.empty())) hops.pop_back();
  if (hops.empty()) return fail(sendError.empty() ? "Nothing on the way answered." : sendError);
  return hops;
}

}  // namespace cr
