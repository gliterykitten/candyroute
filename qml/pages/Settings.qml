// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import CandyRoute 1.0
import ".."
import "../controls"

Page {
    Card {
        width: parent.width; title: "Size"; icon: "layout"
        Opt { last: true; title: "Size of everything"; text: "Used the next time CandyRoute starts."
              Segs { model: [90, 100, 110, 125, 150].map(n => ({ id: String(n), text: n + " %" })); current: String(Store.prefs.uiSize); onPicked: (id) => Store.setPref("uiSize", Number(id)) } }
    }
    Card {
        width: parent.width; title: "Your data"; icon: "file"
        Opt { title: "Where it is"; text: "Settings, relays and themes: ~/.config/candyroute. Sessions and the log: ~/.local/share/candyroute. Nothing is sent anywhere." }
        Opt { last: true; title: "Reset network settings"; text: "Your games, relays, look and history stay."; Btn { text: "Reset"; icon: "undo"; onClicked: { Store.resetPrefs(); Store.say("Settings are back to their defaults.") } } }
    }
}
