// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import CandyRoute 1.0
import ".."
import "../controls"

Page {
    id: page
    signal leave()
    Card {
        width: parent.width; title: "In the background"; icon: "bolt"; main: true
        subtitle: Background.tray ? "CandyRoute has its candy in your system tray" : "This desktop shows no system tray right now, so closing the window exits CandyRoute"
        Opt { title: "Closing the window keeps CandyRoute running"; text: "It stays in the tray, and so does everything it is doing. Click the candy to get the window back."
              Toggle { name: "Closing the window keeps CandyRoute running"; checked: Store.prefs.closeToTray; onToggled: (v) => Store.setPref("closeToTray", v) } }
        Opt { visible: Background.seesMinimize; title: "Minimizing sends it to the tray too"; text: "Off: it stays in the taskbar."
              Toggle { name: "Minimizing sends it to the tray too"; checked: Store.prefs.minimizeToTray; onToggled: (v) => Store.setPref("minimizeToTray", v) } }
        Opt { title: "Open when I log in"; text: "In the tray, without a window. It doesn't optimize until you or a game starts."
              Toggle { name: "Open when I log in"; checked: Background.atLogin; onToggled: (v) => Background.atLogin = v } }
        Column {
            visible: Background.loginHint.length > 0; width: parent.width; spacing: 6; bottomPadding: 8
            T { width: parent.width; wrapMode: Text.WordWrap; text: Background.loginHint; color: Theme.t.rose }
            Field { width: parent.width; text: Background.loginLine; input.readOnly: true }
            Btn { text: "Copy the line"; icon: "copy"; onClicked: Background.copyLoginLine() }
        }
        Opt { last: true; title: "Exit CandyRoute"; text: "Stops optimizing, puts your network back and ends every part of CandyRoute."; Btn { text: "Exit"; icon: "close"; tip: "Exit CandyRoute"; onClicked: page.leave() } }
    }
    Card {
        width: parent.width; title: "Your data"; icon: "file"
        Opt { title: "Where it is"; text: "Settings, relays and themes: ~/.config/candyroute. Sessions and the log: ~/.local/share/candyroute. What CandyRoute contacts is listed under Privacy." }
        Opt { last: true; title: "Reset network settings"; text: "Your games, relays, look and history stay."; Btn { text: "Reset"; icon: "undo"; onClicked: { Store.resetPrefs(); Store.say("Settings are back to their defaults.") } } }
    }
}
