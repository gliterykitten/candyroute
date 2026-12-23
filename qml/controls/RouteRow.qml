// SPDX-License-Identifier: GPL-3.0-or-later
// One route with its measured numbers.
import QtQuick
import CandyRoute 1.0
import ".."

Rectangle {
    id: r
    property var route: ({})
    property bool compact: false
    readonly property bool can: Optimizer.state === "active" && !route.used && (route.ready || route.slot === 0)
    implicitHeight: Math.max(names.height, nums.height) + 18
    radius: Theme.r(10)
    color: route.used ? Theme.t.baby : Theme.alpha(Theme.t.well, 0.6)
    border.color: route.used ? Theme.alpha(Theme.t.hot, 0.7) : Theme.t.lineSoft
    Image { id: ic; x: 11; anchors.verticalCenter: parent.verticalCenter; width: 16; height: 16; sourceSize: Qt.size(32, 32); source: Theme.icon(r.route.kind === "relay" || r.route.kind === "server" ? "server" : r.route.kind === "line" ? "globe" : "route") }
    Column {
        id: names
        anchors.left: ic.right; anchors.leftMargin: 10; anchors.right: nums.left; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter
        T { kind: "strong"; text: (r.route.name || "") + (r.route.used ? "  ·  in use" : ""); width: parent.width; elide: Text.ElideRight }
        T { kind: "tiny"; width: parent.width; elide: Text.ElideRight; color: r.route.error ? Theme.t.rose : Theme.t.textDim; text: r.route.error || r.route.detail || "" }
    }
    Row {
        id: nums
        anchors.right: use.visible ? use.left : parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter
        spacing: r.compact ? 12 : 22
        component N: Column { property string k; property string v; T { kind: "tiny"; text: parent.k; anchors.right: parent.right } T { kind: "strong"; text: parent.v; anchors.right: parent.right } }
        N { k: "Ping"; v: Theme.ms(r.route.ping) }
        N { k: "Jitter"; v: Theme.ms(r.route.jitter) }
        N { k: "Loss"; v: Theme.pct(r.route.loss) }
        N { visible: !r.compact; k: "Stability"; v: Theme.score(r.route.stability) }
    }
    Btn { id: use; visible: !r.compact && r.can; anchors.right: parent.right; anchors.rightMargin: 9; anchors.verticalCenter: parent.verticalCenter; text: "Use"; onClicked: Optimizer.use(r.route.slot) }
}
