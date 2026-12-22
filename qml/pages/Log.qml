// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import CandyRoute 1.0
import ".."
import "../controls"

Item {
    Card {
        id: card
        x: 6; y: 4; width: parent.width - 20; height: parent.height - 14
        title: "Log"; icon: "log"; subtitle: "Newest first. Saved in ~/.local/share/candyroute/candyroute.log"
        extra: Btn { text: "Copy"; icon: "copy"; enabled: Store.log.length > 0; onClicked: { Store.copy(Store.log.join("\n")); Store.say("The log was copied.") } }
        ListView {
            width: parent.width; height: card.height - 2 * card.pad - 58
            clip: true; boundsBehavior: Flickable.StopAtBounds; spacing: 6
            model: Store.log
            delegate: T { required property string modelData; width: ListView.view.width; wrapMode: Text.WordWrap; text: modelData; font.pixelSize: Theme.fsSmall }
            T { visible: !Store.log.length; kind: "dim"; text: "Nothing has happened yet." }
        }
    }
}
