// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import CandyRoute 1.0
import ".."
import "../controls"

Page {
    id: page
    component P: T { width: parent.width; wrapMode: Text.WordWrap; lineHeight: 1.15 }
    Card {
        width: parent.width; main: true
        Row { spacing: 16
            Image { source: "qrc:/assets/icons/candyroute.svg"; width: 72; height: 72; sourceSize: Qt.size(216, 216) }
            Column { anchors.verticalCenter: parent.verticalCenter; T { kind: "hero"; text: "CandyRoute" } T { kind: "dim"; text: "Version " + Store.version + ", GPL-3.0-or-later. The Rubik font: OFL 1.1." } } }
    }
    Card {
        width: parent.width; title: "What it can do"; icon: "check"
        P { text: "CandyRoute measures your normal connection and every other route you have, at the same time. If another one is clearly better, only your game's packets take it. Everything else on this computer stays as it was." }
        P { text: "When you stop, close or even kill CandyRoute, your network goes back to how it was before." }
    }
    Card {
        width: parent.width; title: "What it can't do"; icon: "info"
        P { text: "Distance sets a lower limit: no program can make a server in another continent feel close. A route can only help when your provider's own path is longer or less steady than it needs to be." }
        P { text: "The other routes are CandyRoute's own servers where they exist, relays you add, or a second internet connection. The Servers page shows which exist today. If direct is the best, CandyRoute says so and changes nothing." }
        P { text: "Games over IPv6 keep their normal route. Some games don't allow VPNs or relays; check the rules of yours." }
    }
}
