// SPDX-License-Identifier: GPL-3.0-or-later
#include "wgconf.h"

#include <arpa/inet.h>

#include <algorithm>
#include <cctype>
#include <sstream>

namespace cr {
namespace {

std::string trim(std::string s) {
  const auto space = [](unsigned char c) { return std::isspace(c) != 0; };
  s.erase(s.begin(), std::find_if_not(s.begin(), s.end(), space));
  s.erase(std::find_if_not(s.rbegin(), s.rend(), space).base(), s.end());
  return s;
}

std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
  return s;
}

bool number(const std::string& s, int lo, int hi, int* out) {
  if (s.empty() || s.size() > 6 || !std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c); })) return false;
  *out = std::stoi(s);
  return *out >= lo && *out <= hi;
}

}  // namespace

bool validKey(const std::string& s) {
  return s.size() == 44 && s[43] == '=' &&
         std::all_of(s.begin(), s.end() - 1, [](unsigned char c) { return std::isalnum(c) || c == '+' || c == '/'; });
}
bool validIPv4(const std::string& s) { in_addr a; return inet_pton(AF_INET, s.c_str(), &a) == 1; }
bool validIP(const std::string& s) { in6_addr a; return validIPv4(s) || inet_pton(AF_INET6, s.c_str(), &a) == 1; }
bool validIfName(const std::string& s) {
  return !s.empty() && s.size() <= 15 && s != "." && s != ".." && s[0] != '-' &&
         std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isalnum(c) || c == '_' || c == '.' || c == '-' || c == '@'; });
}

std::string parseWgConf(const std::string& text, WgConf* out) {
  WgConf c;
  std::istringstream in(text);
  std::string line, section;
  int peers = 0;
  while (std::getline(in, line)) {
    if (const auto h = line.find('#'); h != std::string::npos) line.resize(h);
    line = trim(line);
    if (line.empty()) continue;
    if (line.front() == '[') { section = lower(line); peers += section == "[peer]"; continue; }
    const auto eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string key = lower(trim(line.substr(0, eq))), value = trim(line.substr(eq + 1));
    if (section == "[interface]") {
      if (key == "privatekey") c.privateKey = value;
      else if (key == "address") {
        std::istringstream list(value);
        for (std::string a; std::getline(list, a, ',');) {
          a = trim(a);
          a = a.substr(0, a.find('/'));
          if (c.address.empty() && validIPv4(a)) c.address = a;
        }
      } else if (key == "mtu" && !number(value, 576, 9000, &c.mtu)) return "The MTU is not between 576 and 9000.";
    } else if (section == "[peer]" && peers == 1) {
      if (key == "publickey") c.publicKey = value;
      else if (key == "presharedkey") c.presharedKey = value;
      else if (key == "persistentkeepalive") { if (!number(value, 0, 65535, &c.keepalive)) c.keepalive = 25; }
      else if (key == "endpoint") {
        const auto colon = value.rfind(':');
        if (colon == std::string::npos || !number(value.substr(colon + 1), 1, 65535, &c.endpointPort)) return "The Endpoint needs a host and a port.";
        c.endpointHost = value.substr(0, colon);
        if (c.endpointHost.size() > 2 && c.endpointHost.front() == '[') c.endpointHost = c.endpointHost.substr(1, c.endpointHost.size() - 2);
      }
    }
  }
  if (!validKey(c.privateKey)) return "There is no valid PrivateKey. Is this a WireGuard .conf file?";
  if (!validKey(c.publicKey)) return "The [Peer] has no valid PublicKey.";
  if (!c.presharedKey.empty() && !validKey(c.presharedKey)) return "The PresharedKey is not valid.";
  if (c.address.empty()) return "The [Interface] has no IPv4 Address, which CandyRoute needs.";
  if (c.endpointHost.empty()) return "The [Peer] has no Endpoint.";
  if (peers > 1) return "The file has more than one [Peer]. CandyRoute needs one relay per file.";
  *out = c;
  return {};
}

}  // namespace cr
