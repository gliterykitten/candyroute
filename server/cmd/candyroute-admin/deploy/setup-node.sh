#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Turns a fresh Debian or Ubuntu server into a CandyRoute routing server.
# candyroute-admin copies this there over SSH and runs it as root; the folder
# it lies in also holds the program, its settings and its service files.
#
#   setup-node.sh            set up or update; ends by printing the identity
#   setup-node.sh --keep     the operator got back in: cancel the way back
#   setup-node.sh --remove   take CandyRoute away (the SSH and update settings stay)
#
# Should the new firewall or SSH settings lock the operator out, the server
# undoes them by itself after three minutes.
set -euo pipefail
export DEBIAN_FRONTEND=noninteractive LC_ALL=C
ETC=/etc/candyroute-node
say() { echo ":: $*" >&2; }
die() { echo "setup: $*" >&2; exit 1; }
[ "$(id -u)" = 0 ] || die "must run as root"

case "${1:-}" in
  --keep) systemctl stop candyroute-undo.timer 2>/dev/null || true; exit 0 ;;
  --remove)
    systemctl disable --now candyroute-node candyroute-firewall 2>/dev/null || true
    /usr/local/sbin/candyroute-node down 2>/dev/null || true
    rm -rf "$ETC" /usr/local/sbin/candyroute-node /etc/systemd/system/candyroute-{node,firewall}.service /etc/sysctl.d/90-candyroute.conf
    systemctl daemon-reload
    exit 0 ;;
esac

cd "$(dirname "$0")"
. /etc/os-release
case "$ID" in debian|ubuntu) ;; *) die "needs Debian or Ubuntu, this is $ID" ;; esac
[ -d /run/systemd/system ] || die "needs systemd"

# never close the password door before a key is known to open the other one
me=${SUDO_USER:-root}
home=$(getent passwd "$me" | cut -d: -f6)
grep -qsE '^[^#]*(ssh-|ecdsa-|sk-)' "$home/.ssh/authorized_keys" || die "$me has no SSH key on this server. Add yours first: ssh-copy-id"

say "Installing updates and what is needed"
apt-get -qq update
apt-get -qq -y -o Dpkg::Options::=--force-confold upgrade >&2
apt-get -qq -y install wireguard-tools nftables iproute2 iputils-ping unattended-upgrades openssh-server ca-certificates >&2

# every server at a time of its own, so that they never restart together
at=$(printf '%02d:%02d' $((3 + RANDOM % 3)) $((RANDOM % 60)))
say "Automatic security updates, with a restart at $at when one needs it"
cat > /etc/apt/apt.conf.d/52candyroute <<X
APT::Periodic::Update-Package-Lists "1";
APT::Periodic::Unattended-Upgrade "1";
Unattended-Upgrade::Automatic-Reboot "true";
Unattended-Upgrade::Automatic-Reboot-Time "$at";
X
systemctl -q enable --now unattended-upgrades

say "Logs are deleted after a week"
mkdir -p /etc/systemd/journald.conf.d
printf '[Journal]\nMaxRetentionSec=7day\nSystemMaxUse=200M\n' > /etc/systemd/journald.conf.d/candyroute.conf
systemctl restart systemd-journald

say "Kernel settings"
cat > /etc/sysctl.d/90-candyroute.conf <<'X'
net.ipv4.ip_forward = 1
net.ipv4.conf.all.rp_filter = 1
net.ipv4.conf.default.rp_filter = 1
net.ipv4.conf.all.accept_redirects = 0
net.ipv4.conf.default.accept_redirects = 0
net.ipv4.conf.all.send_redirects = 0
net.ipv4.conf.default.send_redirects = 0
net.ipv4.conf.all.accept_source_route = 0
net.ipv6.conf.all.accept_redirects = 0
net.ipv4.tcp_syncookies = 1
kernel.kptr_restrict = 2
kernel.dmesg_restrict = 1
X
sysctl -q -e -p /etc/sysctl.d/90-candyroute.conf || say "some kernel settings were refused"

say "The program"
case "$(uname -m)" in x86_64) arch=amd64 ;; aarch64) arch=arm64 ;; *) die "no program for $(uname -m)" ;; esac
install -m 755 "candyroute-node-$arch" /usr/local/sbin/candyroute-node.new
mv /usr/local/sbin/candyroute-node.new /usr/local/sbin/candyroute-node
id candyroute-node >/dev/null 2>&1 || useradd --system --no-create-home --shell /usr/sbin/nologin candyroute-node
install -d -m 750 -g candyroute-node "$ETC"
wan=$(ip -4 route show default | awk '{ for (i = 1; i < NF; i++) if ($i == "dev") { print $(i + 1); exit } }')
[ -n "$wan" ] || die "no way to the internet"
install -d -m 755 /run/sshd      # Ubuntu takes it away while it updates SSH, and sshd -t needs it
ports=$( (sshd -T | awk '$1 == "port" { print $2 }'; echo "${SSH_CONNECTION:-}" | awk 'NF == 4 { print $4 }') | sort -un | paste -sd,)
sed -e "s/@WAN@/$wan/" -e "s/\"@SSH@\"/$ports/" config.json > "$ETC/config.json"
/usr/local/sbin/candyroute-node init > identity.json
[ -f "$ETC/revoked" ] || : > "$ETC/revoked"
chgrp candyroute-node "$ETC"/*; chmod 640 "$ETC"/*
chown root:root "$ETC/wg.key"; chmod 600 "$ETC/wg.key"      # the service itself never needs it
install -m 644 candyroute-node.service candyroute-firewall.service /etc/systemd/system/
systemctl daemon-reload

say "SSH accepts keys only; firewall"
SSHD=/etc/ssh/sshd_config.d/01-candyroute.conf
install -m 700 "$0" /usr/local/sbin/candyroute-setup
fresh=1; [ -f "$SSHD" ] && systemctl -q is-active candyroute-firewall && fresh=0
if [ $fresh = 1 ]; then
  systemctl stop candyroute-undo.timer 2>/dev/null || true
  systemd-run -q --collect --on-active=180 --unit=candyroute-undo /bin/sh -c "rm -f $SSHD; nft delete table inet candynode; systemctl disable candyroute-firewall candyroute-node; systemctl try-reload-or-restart ssh"
fi
cat > "$SSHD" <<'X'
PasswordAuthentication no
KbdInteractiveAuthentication no
PermitEmptyPasswords no
PermitRootLogin prohibit-password
PubkeyAuthentication yes
MaxAuthTries 3
LoginGraceTime 20
X11Forwarding no
AllowAgentForwarding no
X
sshd -t || { rm -f "$SSHD"; die "SSH refused the new settings, so they were taken back"; }
now=$(sshd -T)
[[ $now == *"passwordauthentication no"* ]] || { rm -f "$SSHD"; die "another SSH setting keeps passwords on; look in /etc/ssh/sshd_config"; }
systemctl try-reload-or-restart ssh

systemctl -q enable candyroute-firewall candyroute-node
systemctl restart candyroute-firewall
systemctl restart candyroute-node
for _ in $(seq 20); do [ -s /run/candyroute-node/status.json ] && break; sleep 0.5; done
[ -s /run/candyroute-node/status.json ] || { journalctl -u candyroute-node -n 20 --no-pager >&2; die "the service didn't start"; }
say "Ready"
echo "IDENTITY $(cat identity.json)"
