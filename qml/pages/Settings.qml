// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import CandyRoute 1.0
import ".."
import "../controls"

Page {
    Card {
        width: parent.width; title: "Your data"; icon: "file"
        Opt { title: "Where it is"; text: "Settings, relays and themes: ~/.config/candyroute. Sessions and the log: ~/.local/share/candyroute. What CandyRoute contacts is listed under Privacy." }
        Opt { last: true; title: "Reset network settings"; text: "Your games, relays, look and history stay."; Btn { text: "Reset"; icon: "undo"; onClicked: { Store.resetPrefs(); Store.say("Settings are back to their defaults.") } } }
    }
}
