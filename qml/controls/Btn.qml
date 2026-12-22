// SPDX-License-Identifier: GPL-3.0-or-later
// A button: soft (a light fill), filled (the primary colour) or outline (no
// fill until pointed at), as Customize > UI Appearance says.
import QtQuick
import ".."

Rectangle {
    id: b
    property string text: ""
    property string icon: ""
    property string tip: ""
    property bool primary: false
    property bool active: false
    readonly property string look: Theme.t.buttonStyle
    readonly property bool strong: primary || (look === "filled" && !active)
    signal clicked()
    implicitHeight: Theme.ctl
    implicitWidth: text.length ? row.implicitWidth + 24 : Theme.ctl
    radius: Theme.r(9)
    opacity: enabled ? 1 : Theme.faded
    color: strong ? (m.pressed ? Qt.darker(Theme.t.hot, 1.08) : m.containsMouse ? Theme.t.hot : Theme.t.pink)
         : m.pressed ? Theme.t.pressed : active ? Theme.t.baby : m.containsMouse ? Theme.t.raised
         : Theme.alpha(Theme.t.buttonBg, look === "outline" ? 0 : 1)
    border.color: strong ? Theme.alpha(Theme.t.hot, 0.8) : active || look === "outline" ? Theme.alpha(Theme.t.hot, 0.6) : Theme.t.line
    border.width: Theme.line
    scale: m.pressed && Theme.lively ? 0.97 : 1
    Behavior on color { ColorAnimation { duration: Theme.quick } }
    Behavior on scale { NumberAnimation { duration: Theme.quick } }
    Row {
        id: row
        anchors.centerIn: parent
        spacing: 7
        Image { visible: b.icon.length > 0; source: visible ? Theme.icon(b.icon, b.strong ? Theme.t.onAccent : Theme.t.icon) : ""; width: Theme.t.buttonSize + 3; height: width; sourceSize: Qt.size(40, 40); anchors.verticalCenter: parent.verticalCenter }
        T { visible: text.length > 0; text: b.text; kind: "button"; color: b.strong ? Theme.t.onAccent : Theme.t.buttonText; anchors.verticalCenter: parent.verticalCenter }
    }
    Press { id: m; radius: b.radius; name: b.text || b.tip; onAct: b.clicked() }
    Tip { text: b.tip; shown: m.containsMouse }
}
