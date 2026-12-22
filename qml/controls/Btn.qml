// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import ".."

Rectangle {
    id: b
    property string text: ""
    property string icon: ""
    property string tip: ""
    property bool primary: false
    property bool active: false
    readonly property bool strong: primary || Theme.t.buttons === "filled"
    signal clicked()
    implicitHeight: Theme.ctl
    implicitWidth: text.length ? row.implicitWidth + 24 : Theme.ctl
    radius: Theme.r(9)
    opacity: enabled ? 1 : 0.45
    color: strong ? (m.pressed ? Qt.darker(Theme.t.pink, 1.08) : m.containsMouse ? Qt.lighter(Theme.t.pink, 1.04) : Theme.t.pink)
         : m.pressed ? Theme.t.press : m.containsMouse ? Theme.t.hover : active ? Theme.t.blush
         : Theme.alpha(Theme.t.card, Theme.t.buttons === "outline" ? 0 : 1)
    border.color: strong || active || Theme.t.buttons === "outline" ? Theme.alpha(Theme.t.hot, 0.6) : Theme.t.line
    scale: m.pressed && Theme.lively ? 0.97 : 1
    Behavior on color { ColorAnimation { duration: Theme.quick } }
    Behavior on scale { NumberAnimation { duration: Theme.quick } }
    Row {
        id: row
        anchors.centerIn: parent
        spacing: 7
        Image { visible: b.icon.length > 0; source: visible ? Theme.icon(b.icon, b.strong ? Theme.t.onPink : Theme.t.icon) : ""; width: Theme.fs + 2; height: width; sourceSize: Qt.size(40, 40); anchors.verticalCenter: parent.verticalCenter }
        T { visible: text.length > 0; text: b.text; color: b.strong ? Theme.t.onPink : Theme.t.text; font.pixelSize: Theme.fsSmall; font.weight: Font.DemiBold; anchors.verticalCenter: parent.verticalCenter }
    }
    Press { id: m; radius: b.radius; name: b.text || b.tip; onAct: b.clicked() }
    Tip { text: b.tip; shown: m.containsMouse }
}
