// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import ".."

Rectangle {
    id: tip
    property string text: ""
    property bool shown: false
    property bool late: false
    Timer { running: tip.shown && tip.text.length > 0; interval: 550; onTriggered: tip.late = true }
    onShownChanged: if (!shown) late = false
    visible: late
    z: 1000
    width: t.implicitWidth + 16; height: t.implicitHeight + 8
    radius: Theme.r(7)
    color: Theme.t.heading
    // stay inside the window
    readonly property point at: visible && parent ? parent.mapToItem(null, 0, 0) : Qt.point(0, 0)
    x: parent ? Math.max(6 - at.x, Math.min((parent.width - width) / 2, (Window.width || 9999) - 6 - at.x - width)) : 0
    y: parent ? (at.y + parent.height + 6 + height > (Window.height || 9999) ? -height - 6 : parent.height + 6) : 0
    T { id: t; anchors.centerIn: parent; text: tip.text; kind: "tiny"; color: Theme.t.card }
}
