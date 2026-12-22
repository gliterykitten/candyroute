// SPDX-License-Identifier: GPL-3.0-or-later
// A bar from 0 to 1 in the chart colours: from pale to strong, or one colour.
import QtQuick
import ".."

Rectangle {
    id: l
    property real value: 0
    property bool bad: false
    implicitWidth: 200; implicitHeight: 8
    radius: Math.min(height / 2, Theme.r(12)); color: Theme.t.trackBg
    readonly property color end: bad ? Theme.t.meterClip : Theme.t.meterHigh
    readonly property bool fade: Theme.t.meterStyle === "gradient"
    Rectangle {
        width: Math.max(0, Math.min(1, l.value)) * parent.width; height: parent.height; radius: parent.radius; visible: width > 0.5
        gradient: Gradient { orientation: Gradient.Horizontal
            GradientStop { position: 0; color: l.fade ? Theme.t.meterLow : l.end } GradientStop { position: 0.5; color: l.fade ? Theme.t.meterMid : l.end } GradientStop { position: 1; color: l.end } }
    }
}
