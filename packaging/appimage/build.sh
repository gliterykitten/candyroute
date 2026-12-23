#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Makes CandyRoute-<version>-x86_64.AppImage. Needs what building CandyRoute
# needs, plus linuxdeploy, appimagetool and the AppImage runtime:
#   packaging/appimage/build.sh <folder with those three> [output folder]
# Build on the oldest system it should run on: glibc isn't included.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
tools=$(cd "$1" && pwd); mkdir -p "${2:-.}"; out=$(cd "${2:-.}" && pwd)
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
dir=$work/CandyRoute.AppDir
export APPIMAGE_EXTRACT_AND_RUN=1

# the helper runs as root, away from the libraries in here, so it brings its own C++ runtime
cmake -S "$root" -B "$work/build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBDIR=lib -DCR_BUILD_TESTS=OFF -DCMAKE_EXE_LINKER_FLAGS="-static-libstdc++ -static-libgcc" >/dev/null
cmake --build "$work/build" -j"$(nproc)" --target candyroute-helper
cp "$work/build/candyroute-helper" "$work/helper"
cmake -S "$root" -B "$work/build" -DCMAKE_EXE_LINKER_FLAGS= >/dev/null
cmake --build "$work/build" -j"$(nproc)"
DESTDIR=$dir cmake --install "$work/build" >/dev/null
rm -r "$dir/usr/lib/candyroute" "$dir/usr/share/polkit-1"          # these only work installed

qml=$(qmake6 -query QT_INSTALL_QML) plugins=$(qmake6 -query QT_INSTALL_PLUGINS) exec=$(qmake6 -query QT_INSTALL_LIBEXECS)
mkdir -p "$dir/usr/qml" "$dir/usr/plugins"
"$exec/qmlimportscanner" -rootPath "$root/qml" -importPath "$qml" | python3 -I -c '
import json, sys
for m in json.load(sys.stdin):
    if m.get("path"): print(m["path"])' | sort -u | while read -r p; do
  to=$dir/usr/qml/${p#"$qml"/}; mkdir -p "$to"; cp -L "$p"/* "$to/" 2>/dev/null || true       # folders inside are modules of their own
done
# the file window loads these by itself, so the scanner doesn't see them; without them it closes the app
for m in QtQuick/Templates QtQuick/Layouts QtQuick/Controls QtQuick/Controls/impl QtQuick/Controls/Basic QtQuick/Controls/Basic/impl QtQuick/Controls/Fusion QtQuick/Controls/Fusion/impl Qt/labs/folderlistmodel; do
  [ -f "$qml/$m/qmldir" ] || { echo "The Qt module $m isn't installed."; exit 1; }
  mkdir -p "$dir/usr/qml/$m"; find "$qml/$m" -maxdepth 1 -type f -exec cp -L -t "$dir/usr/qml/$m/" {} +
done
for p in platforms/libqxcb.so platforms/libqwayland-generic.so platforms/libqwayland-egl.so platforms/libqoffscreen.so \
         tls/libqopensslbackend.so iconengines imageformats platforminputcontexts xcbglintegrations \
         wayland-decoration-client wayland-graphics-integration-client wayland-shell-integration; do
  mkdir -p "$dir/usr/plugins/$(dirname "$p")"; cp -rL "$plugins/$p" "$dir/usr/plugins/$(dirname "$p")/"
done
printf '[Paths]\nPrefix = ..\nPlugins = plugins\nQmlImports = qml\nQml2Imports = qml\n' > "$dir/usr/bin/qt.conf"

args=()
while read -r f; do args+=(--deploy-deps-only "$f"); done < <(find "$dir/usr/qml" "$dir/usr/plugins" -name '*.so' -printf '%h\n' | sort -u)
# Qt loads OpenSSL by name, so nothing else says that it is needed
for l in libssl.so.3 libcrypto.so.3; do args+=(--library "$(ldconfig -p | awk -v l=$l '$1 == l && /x86-64/ {print $NF; exit}')"); done
"$tools/linuxdeploy" --appdir "$dir" --executable "$dir/usr/bin/candyroute" --executable "$dir/usr/bin/candyroute-bench" \
  --desktop-file "$dir/usr/share/applications/candyroute.desktop" --icon-file "$dir/usr/share/icons/hicolor/256x256/apps/candyroute.png" "${args[@]}" > "$work/log" 2>&1 || { tail -n 30 "$work/log"; exit 1; }
install -Dm644 "$root/LICENSE" "$dir/usr/share/licenses/candyroute/LICENSE"
install -Dm644 "$root/assets/fonts/Rubik-OFL.txt" "$dir/usr/share/licenses/candyroute/Rubik-OFL.txt"
install -m755 "$work/helper" "$dir/usr/bin/candyroute-helper"

version=$(sed -n 's/^project(candyroute VERSION \([0-9.]*\).*/\1/p' "$root/CMakeLists.txt")
ARCH=x86_64 "$tools/appimagetool" --no-appstream --runtime-file "$tools/runtime" "$dir" "$out/CandyRoute-$version-x86_64.AppImage" > "$work/log" 2>&1 || { tail -n 30 "$work/log"; exit 1; }
ls -lh "$out/CandyRoute-$version-x86_64.AppImage"
