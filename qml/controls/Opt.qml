// SPDX-License-Identifier: GPL-3.0-or-later
// One setting: what it is on the left, its control on the right, or below
// when there isn't room for both.
import QtQuick
import ".."

Item {
    id: o
    property string title
    property string text: ""
    property bool last: false
    default property alias control: slot.data
    width: parent ? parent.width : 400
    readonly property bool stacked: slot.childrenRect.width > width * 0.62 || width - slot.childrenRect.width < 190
    implicitHeight: (stacked ? words.implicitHeight + 8 + slot.height : Math.max(words.implicitHeight, slot.height)) + Theme.sp(14)
    opacity: enabled ? 1 : Theme.faded
    Column {
        id: words
        y: o.stacked ? Theme.sp(6) : (o.height - height) / 2
        width: o.stacked ? o.width : o.width - slot.width - 18
        spacing: 1
        T { kind: "strong"; text: o.title; width: parent.width; wrapMode: Text.WordWrap }
        T { visible: text.length > 0; kind: "dim"; text: o.text; width: parent.width; wrapMode: Text.WordWrap }
    }
    Item {
        id: slot
        width: childrenRect.width; height: childrenRect.height
        x: o.stacked ? 0 : o.width - width
        y: o.stacked ? words.y + words.height + 8 : (o.height - height) / 2
    }
    Rectangle { visible: !o.last; anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.t.lineSoft }
}
