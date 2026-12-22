// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import CandyRoute 1.0
import ".."
import "../controls"

Page {
    id: page
    readonly property var p: Store.prefs
    component Num: Slide { property string key; value: page.p[key]; onMoved: (v) => Store.setPref(key, v) }
    Card {
        width: parent.width; title: "Comparing"; icon: "chart"; main: true
        subtitle: "All routes are measured at the same moment, so a busy evening affects each of them equally."
        Opt { title: "Default region"; text: "For games without a region of their own."; Pick { model: Library.regions; current: page.p.region; onPicked: (id) => Store.setPref("region", id) } }
        Opt { title: "Length of the comparison"; text: "Longer notices rare spikes and loss better."; Num { key: "compareSec"; name: "Length of the comparison"; from: 5; to: 60; format: (v) => v + " s" } }
        Opt { last: true; title: "Measurements while playing"; text: "Per route, each second. One is about 0.5 kbit/s."; Num { key: "probeRate"; name: "Measurements while playing"; from: 1; to: 5; format: (v) => v + " / s" } }
    }
    Card {
        width: parent.width; title: "Switching"; icon: "route"
        subtitle: "A route has to be clearly better, for a while, before anything changes. That avoids jumping back and forth."
        Opt { title: "Switch while playing"; text: "Off: the route chosen at the start stays, unless it stops answering."; Toggle { name: "Switch while playing"; checked: page.p.autoSwitch; onToggled: (v) => Store.setPref("autoSwitch", v) } }
        Opt { title: "Better by at least"; text: "In ping, with jitter and loss counted in: each ms of jitter costs 2 ms, each percent lost 6 ms."; Num { key: "minGainMs"; name: "Better by at least, milliseconds"; from: 1; to: 50; format: (v) => v + " ms" } }
        Opt { title: "And by at least"; Num { key: "minGainPct"; name: "Better by at least, percent"; from: 0; to: 50; format: (v) => v + " %" } }
        Opt { title: "For this long"; Num { key: "holdSec"; name: "Better for this long"; from: 5; to: 120; step: 5; format: (v) => v + " s" } }
        Opt { last: true; title: "Pause between switches"; Num { key: "cooldownSec"; name: "Pause between switches"; from: 10; to: 600; step: 10; format: (v) => Theme.time(v) } }
    }
    Card {
        width: parent.width; title: "This computer"; icon: "bolt"
        Opt { title: "Compare every internet connection"; text: "If this computer is online twice, say by cable and Wi-Fi, each one counts as a route."; Toggle { name: "Compare every internet connection"; checked: page.p.useLines; onToggled: (v) => Store.setPref("useLines", v) } }
        Opt { title: "Keep Wi-Fi awake while optimizing"; text: "Wi-Fi power saving adds jitter. It is turned back on at the end. Needs the iw program."; Toggle { name: "Keep Wi-Fi awake while optimizing"; checked: page.p.wifiPower; onToggled: (v) => Store.setPref("wifiPower", v) } }
        Opt { title: "Start when a game starts"; text: "While CandyRoute is open. You may be asked for your password."; Toggle { name: "Start when a game starts"; checked: page.p.autoStart; onToggled: (v) => Store.setPref("autoStart", v) } }
        Opt { last: true; title: "Stop when the game closes"; Toggle { name: "Stop when the game closes"; checked: page.p.stopOnExit; onToggled: (v) => Store.setPref("stopOnExit", v) } }
    }
}
