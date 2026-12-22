// SPDX-License-Identifier: GPL-3.0-or-later
// A rounded card in the chosen frame, with an optional header. What is put
// inside stacks vertically.
import QtQuick
import CandyRoute 1.0
import ".."

Item {
    id: card
    property string title: ""
    property string subtitle: ""
    property string icon: ""
    property bool main: false                 // keeps its frame when only main cards have one
    property int spacing: Theme.sp(10)
    readonly property bool framed: Theme.t.frameOn === "all" || main
    readonly property int pad: Theme.pad + (framed ? Theme.framePad : 0)
    readonly property int innerWidth: width - 2 * pad
    default property alias content: body.data
    property alias extra: right.data          // on the right of the header
    implicitHeight: col.implicitHeight + 2 * pad

    Shade {}
    Rectangle { anchors.fill: parent; radius: Theme.radius; color: Theme.alpha(Theme.t.panel, Theme.cardAlpha) }
    FrameItem {
        anchors.fill: parent
        kind: card.framed ? Theme.t.frame : (Theme.t.frame === "none" ? "none" : "line")
        color: card.framed ? Theme.t.frameColor : Theme.t.lineSoft
        fill: Theme.t.panel
        thickness: card.framed ? Theme.frameWidth : Theme.t.border
        radius: Theme.radius
    }
    Column {
        id: col
        x: card.pad; y: card.pad
        width: card.innerWidth
        spacing: card.spacing
        Item {
            visible: card.title.length > 0
            width: parent.width
            readonly property int lead: badge.visible ? badge.width + 10 : 0
            readonly property bool tight: right.width > 0 && lead + name.implicitWidth + 14 + right.width > width    // extras get a line of their own
            height: Math.max(badge.height, names.height) + (tight ? right.height + 8 : 0)
            Rectangle {
                id: badge
                visible: card.icon.length > 0
                width: 28; height: 28; radius: Theme.r(9)
                color: Theme.t.baby
                Image { anchors.centerIn: parent; source: card.icon.length ? Theme.icon(card.icon) : ""; width: 16; height: 16; sourceSize: Qt.size(32, 32) }
            }
            Column {
                id: names
                x: parent.lead
                y: Math.max(0, (badge.height - height) / 2)
                width: parent.width - x - (parent.tight || !right.width ? 0 : right.width + 14)
                T { id: name; kind: "title"; text: card.title; width: Math.min(implicitWidth, parent.width); elide: Text.ElideRight }
                T { visible: text.length > 0; kind: "dim"; text: card.subtitle; width: parent.width; wrapMode: Text.WordWrap }
            }
            Row { id: right; spacing: 8; anchors.right: parent.right; y: parent.tight ? parent.height - height : Math.max(0, (badge.height - height) / 2) }
        }
        Column { id: body; width: parent.width; spacing: card.spacing }
    }
}
