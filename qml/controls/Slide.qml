// SPDX-License-Identifier: GPL-3.0-or-later
// A pill slider. Near the end of the fill you take hold of the value where
// it is; elsewhere a press jumps there. Shift moves it finer, the wheel and
// the arrow keys move it in steps, and a double-click brings the usual value
// back. Customize > Sliders sets the steps. moved() follows the pointer,
// released() ends a change.
import QtQuick
import CandyRoute 1.0
import ".."

Item {
    id: s
    property real from: 0
    property real to: 100
    property real value: 0
    property real step: 1
    property var usual: undefined       // what a double-click goes back to
    property string name: ""
    property var format: (v) => String(v)
    signal moved(real value)
    signal released()
    implicitWidth: 230; implicitHeight: Math.max(Theme.ctl, Theme.bar + 8)
    activeFocusOnTab: true
    z: m.pressed ? 20 : 0
    opacity: enabled ? 1 : Theme.faded
    readonly property real norm: Math.max(0, Math.min(1, (value - from) / (to - from)))
    readonly property real notch: ({ fine: 0.005, normal: 0.01, coarse: 0.02 })[Store.prefs.wheelStep]
    function clamp(n) { return Math.max(0, Math.min(1, n)) }
    function send(n) { moved(Math.max(from, Math.min(to, Math.round((from + clamp(n) * (to - from)) / step) * step))) }
    function nudge(steps, fine) {      // at least one whole step, so every notch does something
        const d = steps * notch * (to - from) / (fine ? Store.prefs.fineFactor : 1)
        send((value + (Math.abs(d) < step ? Math.sign(steps) * step : d) - from) / (to - from))
        rest.restart()
    }
    function reset() { if (usual !== undefined) { moved(usual); released() } }
    Timer { id: rest; interval: 400; onTriggered: s.released() }
    Accessible.role: Accessible.Slider
    Accessible.name: name
    Keys.onPressed: (e) => {
        const fine = (e.modifiers & Qt.ShiftModifier) !== 0
        if (e.key === Qt.Key_Right || e.key === Qt.Key_Up) nudge(1, fine)
        else if (e.key === Qt.Key_Left || e.key === Qt.Key_Down) nudge(-1, fine)
        else if (e.key === Qt.Key_PageUp) { send(norm + 0.1); rest.restart() }
        else if (e.key === Qt.Key_PageDown) { send(norm - 0.1); rest.restart() }
        else if (e.key === Qt.Key_Home) reset()
        else return
        e.accepted = true
    }
    Item {
        id: bar
        anchors.left: parent.left; anchors.right: num.left; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter
        height: Theme.bar + (m.pressed ? 3 : m.containsMouse ? 2 : 0)
        Behavior on height { NumberAnimation { duration: Theme.quick } }
        readonly property real edge: Math.max(height, s.norm * width)
        readonly property color fill: m.pressed || m.containsMouse ? Qt.darker(Theme.t.sliderFill, 1.05) : Theme.t.sliderFill
        Rectangle {
            width: bar.edge; height: parent.height; radius: Math.min(height / 2, Theme.r(12))
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: Theme.t.sliderStyle === "gradient" ? Theme.t.pink : bar.fill }
                GradientStop { position: 1; color: bar.fill }
            }
        }
        Rectangle { x: bar.edge + 3; width: Math.max(0, parent.width - x); visible: width > 1; height: parent.height; radius: Math.min(height / 2, width / 2, Theme.r(12)); color: Theme.t.trackBg }
        Rectangle { visible: s.activeFocus && !m.containsMouse; anchors.fill: parent; anchors.margins: -3; radius: height / 2; color: "transparent"; border.color: Theme.alpha(Theme.t.focus, 0.75); border.width: 2 }
        Rectangle {      // the value, above the bar while you drag
            objectName: "bubble"
            visible: m.pressed && Store.prefs.sliderBubble
            width: bt.implicitWidth + 18; height: bt.implicitHeight + 8; radius: height / 2
            x: Math.max(-6, Math.min(bar.width - width + 6, s.norm * bar.width - width / 2)); y: -height - 7
            color: Theme.t.roseText
            T { id: bt; anchors.centerIn: parent; kind: "dim"; font.weight: Font.Medium; text: s.format(s.value); color: Theme.t.onStrong }
        }
        MouseArea {
            id: m
            property real pressedAt: 0
            property real start: 0
            anchors.fill: parent; anchors.margins: -5
            hoverEnabled: true; preventStealing: true
            cursorShape: Qt.PointingHandCursor
            onPressed: (e) => {
                s.forceActiveFocus()
                pressedAt = e.x
                const fine = (e.modifiers & Qt.ShiftModifier) !== 0, near = Math.abs(e.x - 5 - s.norm * bar.width) <= 8
                start = near || fine ? s.norm : s.clamp((e.x - 5) / bar.width)
                if (!near && !fine) s.send(start)
            }
            onPositionChanged: (e) => { if (pressed && Math.abs(e.x - pressedAt) >= 2) s.send(start + (e.x - pressedAt) / bar.width / ((e.modifiers & Qt.ShiftModifier) ? Store.prefs.fineFactor : 1)) }
            onReleased: s.released()
            onCanceled: s.released()
            onDoubleClicked: if (Store.prefs.doubleClickReset) s.reset()
            onWheel: (w) => {      // only a slider you clicked, so scrolling a page changes nothing
                if (!s.activeFocus) { w.accepted = false; return }
                s.nudge((w.angleDelta.y || w.angleDelta.x) / 120, (w.modifiers & Qt.ShiftModifier) !== 0)
            }
        }
    }
    Tag { id: num; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; width: Math.max(58, implicitWidth); text: s.format(s.value); tone: m.pressed ? "on" : "soft" }
}
