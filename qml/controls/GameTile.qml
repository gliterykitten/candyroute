// SPDX-License-Identifier: GPL-3.0-or-later
// A game's picture: its Steam cover when Steam has one on this computer,
// otherwise its first letters on a colour of its own.
import QtQuick
import ".."

Rectangle {
    id: g
    property var game: ({})
    readonly property string name: game.name || ""
    readonly property int hue: { let h = 7; for (let i = 0; i < name.length; ++i) h = (h * 31 + name.charCodeAt(i)) % 997; return h }
    radius: Theme.r(10)
    color: Qt.tint(Theme.t.blush, Theme.alpha([Theme.t.pink, Theme.t.hot, Theme.t.second, Theme.t.press][hue % 4], 0.25 + hue % 5 * 0.07))
    T { anchors.centerIn: parent; visible: art.status !== Image.Ready; text: g.name.replace(/[^\p{L}\p{N} ]/gu, "").split(" ").filter(w => w.length).slice(0, 2).map(w => w[0]).join("").toUpperCase()
        font.pixelSize: Math.max(12, Math.min(g.width, g.height) * 0.36); font.weight: Font.Bold; color: Theme.t.accentText }
    Image { id: art; anchors.fill: parent; anchors.margins: 1; source: g.game.cover || ""; asynchronous: true; fillMode: Image.PreserveAspectCrop; sourceSize.width: 300; visible: status === Image.Ready }
}
