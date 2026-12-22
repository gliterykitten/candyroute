// SPDX-License-Identifier: GPL-3.0-or-later
// A few choices side by side, wrapping when they don't fit: [{id, text}].
import QtQuick
import ".."

Rectangle {
    id: seg
    property var model: []
    property string current: ""
    property real maxWidth: 10000
    signal picked(string id)
    readonly property real natural: { let w = 0; for (let i = 0; i < rep.count; ++i) w += rep.itemAt(i) ? rep.itemAt(i).width : 0; return w }
    implicitWidth: Math.min(maxWidth, natural + 7)
    implicitHeight: flow.implicitHeight + 6
    radius: Math.min(Theme.r(17), height / 2)
    color: Theme.t.well
    border.color: Theme.t.hairline
    Flow {
        id: flow
        x: 3; y: 3; width: parent.width - 6
        Repeater {
            id: rep
            model: seg.model
            Rectangle {
                required property var modelData
                readonly property bool on: modelData.id === seg.current
                width: lbl.implicitWidth + 24; height: Theme.ctl - 6
                radius: Math.min(Theme.r(14), height / 2)
                color: on ? Theme.t.card : Theme.alpha(Theme.t.card, m.containsMouse ? 0.5 : 0)
                border.color: Theme.alpha(Theme.t.hot, on ? 0.6 : 0)
                Behavior on color { ColorAnimation { duration: Theme.quick } }
                T { id: lbl; anchors.centerIn: parent; text: parent.modelData.text; font.pixelSize: Theme.fsSmall; font.weight: Font.Medium; color: parent.on ? Theme.t.accentText : Theme.t.soft }
                Press { id: m; radius: parent.radius; name: parent.modelData.text; onAct: seg.picked(parent.modelData.id) }
            }
        }
    }
}
