// SPDX-License-Identifier: GPL-3.0-or-later
// The part every clickable thing shares: pointer, keyboard focus and its ring.
import QtQuick
import ".."

MouseArea {
    id: m
    property real radius: Theme.r(9)
    property string name: ""
    signal act()
    anchors.fill: parent
    hoverEnabled: true
    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
    activeFocusOnTab: enabled
    onClicked: act()
    Keys.onPressed: (e) => { if (e.key === Qt.Key_Space || e.key === Qt.Key_Return || e.key === Qt.Key_Enter) { e.accepted = true; act() } }
    Accessible.role: Accessible.Button
    Accessible.name: name
    Accessible.onPressAction: act()
    Rectangle { visible: m.activeFocus; anchors.fill: parent; anchors.margins: -3; radius: m.radius + 3; color: "transparent"; border.color: Theme.alpha(Theme.t.focus, 0.75); border.width: 2 }
}
