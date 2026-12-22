// SPDX-License-Identifier: GPL-3.0-or-later
// A soft shadow from two see-through shapes: no shader, no extra layer.
import QtQuick
import CandyRoute 1.0
import ".."

Item {
    id: s
    property real radius: Theme.radius
    readonly property real k: Theme.t.shadowStrength / 100 * (Look.dark ? 3 : 1)
    anchors.fill: parent
    z: -1
    visible: Theme.t.shadowStrength > 0
    Rectangle { anchors.fill: parent; anchors.margins: -1; anchors.topMargin: 2; anchors.bottomMargin: -5; radius: s.radius + 2; color: Theme.alpha(Theme.t.shadow, 0.035 * s.k) }
    Rectangle { anchors.fill: parent; anchors.topMargin: 1; anchors.bottomMargin: -2; radius: s.radius; color: Theme.alpha(Theme.t.shadow, 0.055 * s.k) }
}
