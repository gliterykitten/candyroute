// SPDX-License-Identifier: GPL-3.0-or-later
// A pill slider. moved() follows the pointer, released() ends the drag.
import QtQuick
import ".."

Item {
    id: s
    property real from: 0
    property real to: 100
    property real value: 0
    property real step: 1
    property string name: ""
    property var format: (v) => String(v)
    signal moved(real value)
    signal released()
    implicitWidth: 230; implicitHeight: Theme.ctl
    activeFocusOnTab: true
    readonly property real norm: Math.max(0, Math.min(1, (value - from) / (to - from)))
    function send(n) { moved(Math.max(from, Math.min(to, Math.round((from + n * (to - from)) / step) * step))) }
    Accessible.role: Accessible.Slider
    Accessible.name: name
    Keys.onPressed: (e) => {
        const d = e.key === Qt.Key_Right || e.key === Qt.Key_Up ? 1 : e.key === Qt.Key_Left || e.key === Qt.Key_Down ? -1 : 0
        if (d) { moved(Math.max(from, Math.min(to, value + d * step))); released(); e.accepted = true }
    }
    Item {
        id: bar
        anchors.left: parent.left; anchors.right: num.left; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter
        height: 14 + (m.pressed ? 3 : m.containsMouse ? 2 : 0)
        Behavior on height { NumberAnimation { duration: Theme.quick } }
        readonly property real edge: Math.max(height, s.norm * width)
        Rectangle {
            width: bar.edge; height: parent.height; radius: Math.min(height / 2, Theme.r(12))
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: Theme.t.gradientFills ? Theme.t.pink : Theme.t.hot }
                GradientStop { position: 1; color: Theme.t.hot }
            }
        }
        Rectangle { x: bar.edge + 3; width: Math.max(0, parent.width - x); visible: width > 1; height: parent.height; radius: Math.min(height / 2, width / 2, Theme.r(12)); color: Theme.t.track }
        Rectangle { visible: s.activeFocus; anchors.fill: parent; anchors.margins: -3; radius: height / 2; color: "transparent"; border.color: Theme.alpha(Theme.t.hot, 0.75); border.width: 2 }
        MouseArea {
            id: m
            anchors.fill: parent; anchors.margins: -5
            hoverEnabled: true; preventStealing: true
            cursorShape: Qt.PointingHandCursor
            function at(x) { s.send(Math.max(0, Math.min(1, (x - 5) / bar.width))) }
            onPressed: (e) => { s.forceActiveFocus(); at(e.x) }
            onPositionChanged: (e) => { if (pressed) at(e.x) }
            onReleased: s.released()
            onCanceled: s.released()
        }
    }
    Tag { id: num; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; width: Math.max(58, implicitWidth); text: s.format(s.value) }
}
