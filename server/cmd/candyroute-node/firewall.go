// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"fmt"
	"net/netip"
	"strings"
)

// Places a device must never reach through this server: its provider's inner
// network, the cloud's metadata service, and everything else that isn't the
// public internet.
const notPublic = "0.0.0.0/8, 10.0.0.0/8, 100.64.0.0/10, 127.0.0.0/8, 169.254.0.0/16, 172.16.0.0/12, 192.0.0.0/24, 192.168.0.0/16, 198.18.0.0/15, 224.0.0.0/3"

// firewall returns the whole rule set. Everything is refused unless a line
// here allows it, and nothing is logged with an address.
func firewall(c *Config) string {
	list := func(ports []int) string {
		return strings.Trim(strings.Join(strings.Fields(fmt.Sprint(ports)), ", "), "[]")
	}
	var v4, v6 []string
	for _, f := range c.SSHFrom {
		if p, err := netip.ParsePrefix(f); err == nil && p.Addr().Is4() {
			v4 = append(v4, f)
		} else {
			v6 = append(v6, f)
		}
	}
	ssh := []string{""}
	if len(c.SSHFrom) > 0 {
		ssh = nil
		if len(v4) > 0 {
			ssh = append(ssh, "ip saddr { "+strings.Join(v4, ", ")+" } ")
		}
		if len(v6) > 0 {
			ssh = append(ssh, "ip6 saddr { "+strings.Join(v6, ", ")+" } ")
		}
	}
	var sshRules strings.Builder
	for _, from := range ssh {
		fmt.Fprintf(&sshRules, "  %stcp dport { %s } ct state new jump ssh\n", from, list(c.SSHPorts))
	}
	r := strings.NewReplacer("$SSH", strings.TrimRight(sshRules.String(), "\n"), "$IF", ifName, "$WAN", c.WAN, "$NET", c.net.String(), "$GW", c.gateway().String(),
		"$API", fmt.Sprint(c.API), "$PORT", fmt.Sprint(c.Port), "$PRIVATE", notPublic)
	return r.Replace(`table inet $IF
delete table inet $IF
table inet $IF {
 set ssh4 { type ipv4_addr; flags dynamic,timeout; timeout 1m; size 65535; }
 set ssh6 { type ipv6_addr; flags dynamic,timeout; timeout 1m; size 65535; }
 set api4 { type ipv4_addr; flags dynamic,timeout; timeout 1m; size 65535; }
 set busy { type ipv4_addr; flags dynamic,timeout; timeout 10s; size 65535; }
 chain ssh {
  add @ssh4 { ip saddr limit rate over 10/minute burst 10 packets } counter drop
  add @ssh6 { ip6 saddr limit rate over 10/minute burst 10 packets } counter drop
  accept
 }
 chain input {
  type filter hook input priority filter; policy drop;
  iifname "$IF" jump players
  ct state established,related accept
  ct state invalid drop
  iif lo accept
  icmp type { destination-unreachable, time-exceeded, parameter-problem } accept
  icmp type echo-request limit rate 5000/second accept
  icmpv6 type { destination-unreachable, packet-too-big, time-exceeded, parameter-problem, nd-neighbor-solicit, nd-neighbor-advert, nd-router-advert } accept
  icmpv6 type echo-request limit rate 1000/second accept
  udp sport 67 udp dport 68 accept
  udp sport 547 udp dport 546 accept
  udp dport $PORT accept
  tcp dport $API ct state new add @api4 { ip saddr limit rate over 120/minute burst 60 packets } counter drop
  tcp dport $API accept
$SSH
  counter drop
 }
 chain players {
  ip saddr $NET icmp type echo-request ip daddr $GW limit rate 1000/second accept
  counter drop
 }
 chain forward {
  type filter hook forward priority filter; policy drop;
  iifname "$IF" oifname "$IF" counter drop
  iifname "$IF" ip saddr != $NET counter drop
  iifname "$IF" ip daddr { $PRIVATE } counter drop
  iifname "$IF" tcp dport { 25, 465, 587, 135, 139, 445, 23 } counter drop
  ct state established,related accept
  ct state invalid drop
  iifname "$IF" ct state new add @busy { ip saddr limit rate over 200/second burst 400 packets } counter drop
  iifname "$IF" oifname "$WAN" meta nfproto ipv4 accept
  counter drop
 }
 chain mss {
  type filter hook forward priority mangle; policy accept;
  tcp flags syn / syn,rst tcp option maxseg size set rt mtu
 }
 chain nat {
  type nat hook postrouting priority srcnat; policy accept;
  oifname "$WAN" ip saddr $NET masquerade
 }
}
`)
}
