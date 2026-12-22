// SPDX-License-Identifier: GPL-3.0-or-later
// Reads WireGuard .conf files. Only the fields a relay needs are kept:
// PostUp and the other script hooks are never read, let alone run.
#pragma once
#include <string>

namespace cr {

struct WgConf {
  std::string privateKey, publicKey, presharedKey;   // base64
  std::string address;        // the tunnel's own IPv4 address, without /prefix
  std::string endpointHost;
  int endpointPort = 0;
  int keepalive = 25;
  int mtu = 0;                // 0: WireGuard's default
};

/// Empty string when the text is a usable config, otherwise what is wrong.
std::string parseWgConf(const std::string& text, WgConf* out);

bool validKey(const std::string& s);       // 32 bytes of base64
bool validIPv4(const std::string& s);
bool validIP(const std::string& s);
bool validIfName(const std::string& s);

}  // namespace cr
