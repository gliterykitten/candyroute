#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# The tray, for real: Waybar in a sway without a screen. Pass the program to try.
# Needs sway, waybar and gdbus. Uses its own settings, not yours.
#   tests/test_tray.sh build/candyroute
if [ "$1" != inside ]; then
  APP=$(realpath "${1:?which program?}") ME=$(realpath "$0") W=$(mktemp -d); export APP ME W
  export HOME=$W XDG_RUNTIME_DIR=$W/run XDG_CONFIG_HOME=$W/config XDG_DATA_HOME=$W/data WLR_BACKENDS=headless WLR_RENDERER=pixman WLR_LIBINPUT_NO_DEVICES=1 QT_QPA_PLATFORM=wayland
  mkdir -p -m700 "$W"/{run,config/waybar,data}
  echo '{ "modules-right": ["tray"], "tray": { "icon-size": 24 } }' > "$W/config/waybar/config"
  echo "exec sh -c 'bash \"$ME\" inside > $W/result 2>&1; swaymsg exit'" > "$W/sway"
  timeout 100 dbus-run-session -- sway -c "$W/sway" > "$W/sway.log" 2>&1
  cat "$W/result"; grep -q "all passed" "$W/result"; r=$?; rm -rf "$W"; exit $r
fi
bad=0; bar=
try() { for _ in $(seq 40); do if eval "$2"; then echo "  ok    $1"; return; fi; sleep 0.2; done; echo "  FAIL  $1"; bad=$((bad + 1)); }
start() { "$APP" "$@" >> "$W/app.log" 2>&1 & }
window() { swaymsg -t get_tree | grep -q '"name": "CandyRoute"'; }
count() { local n=0 p; for p in $(pgrep -x candyroute); do grep -qz "^W=$W$" "/proc/$p/environ" 2>/dev/null && n=$((n + 1)); done; echo $n; }
item() { gdbus call --session --dest org.kde.StatusNotifierWatcher --object-path /StatusNotifierWatcher --method org.freedesktop.DBus.Properties.Get org.kde.StatusNotifierWatcher RegisteredStatusNotifierItems 2>/dev/null | grep -oE ":1\.[0-9]+" | head -1; }
click() { gdbus call --session --dest "$(item)" --object-path /StatusNotifierItem --method org.kde.StatusNotifierItem.Activate 0 0 > /dev/null; }
menu() { gdbus call --session --dest "$(item)" --object-path /MenuBar --method com.canonical.dbusmenu.Event "$1" clicked "<''>" 0 > /dev/null; }
bar() { waybar >> "$W/bar.log" 2>&1 & bar=$!; }
close() { swaymsg '[title="CandyRoute"] kill' > /dev/null; }

start --tray;  try "starts" '[ "$(count)" = 1 ]'; sleep 2; try "without a window" '! window'
bar;           try "is in a bar that came later" '[ -n "$(item)" ]'
click;         try "a click opens the window" window; sleep 0.5
close;         try "closing hides it" '! window'; try "and it keeps running" '[ "$(count)" = 1 ]'
start;         try "a second start shows the first window" window; try "and ends" '[ "$(count)" = 1 ]'
kill $bar; sleep 1; bar; try "is in a restarted bar" '[ -n "$(item)" ]'; sleep 1
close;         try "hidden again" '! window'; menu 1; try "Open CandyRoute" window
menu 5;        try "Exit CandyRoute ends it" '[ "$(count)" = 0 ]'; try "the icon is gone" '[ -z "$(item)" ]'
kill $bar; sleep 1; start; try "opens without a bar" window; sleep 1
close;         try "closing then exits, nothing hides" '[ "$(count)" = 0 ]'
start;         try "opens again" window; for p in $(pgrep -x candyroute); do grep -qz "^W=$W$" "/proc/$p/environ" && kill "$p"; done; try "SIGTERM ends it" '[ "$(count)" = 0 ]'
[ $bad = 0 ] && echo "all passed" || { echo "$bad failed"; cat "$W/app.log"; }
