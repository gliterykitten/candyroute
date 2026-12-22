// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import ".."

Rectangle {
    id: s
    property bool checked: false
    property string name: ""
    signal toggled(bool on)
    implicitWidth: Math.round(height * 1.8); implicitHeight: Math.round(Theme.ctl * 0.74)
    radius: height / 2
    opacity: enabled ? 1 : Theme.faded
    color: checked ? Theme.t.sliderFill : Theme.t.trackBg
    border.width: Theme.line
    border.color: checked ? Qt.darker(Theme.t.sliderFill, 1.08) : Theme.t.line
    Behavior on color { ColorAnimation { duration: Theme.normal } }
    Rectangle {
        width: s.height - 6; height: width; radius: width / 2; y: 3
        x: s.checked ? s.width - width - 3 : 3
        color: Theme.t.thumb
        Behavior on x { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }
    }
    Press { radius: s.radius; name: s.name; onAct: s.toggled(!s.checked); Accessible.role: Accessible.CheckBox; Accessible.checked: s.checked }
}
