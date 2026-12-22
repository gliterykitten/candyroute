#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds candyroute-admin for this computer, and candyroute-node for servers.
#   server/build.sh [folder]
set -e
out=${1:-"$PWD/build-server"}
mkdir -p "$out"; out=$(cd "$out" && pwd)
cd "$(dirname "$0")"
export CGO_ENABLED=0
go build -trimpath -o "$out/candyroute-admin" ./cmd/candyroute-admin
for arch in amd64 arm64; do GOOS=linux GOARCH=$arch go build -trimpath -ldflags "-s -w" -o "$out/candyroute-node-$arch" ./cmd/candyroute-node; done
echo "$out/candyroute-admin"
