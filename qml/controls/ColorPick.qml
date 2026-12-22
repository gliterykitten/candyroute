// SPDX-License-Identifier: GPL-3.0-or-later
// One colour token: a swatch that unfolds into hue, saturation and
// brightness, and a field for the exact value.
import QtQuick
import CandyRoute 1.0
import ".."

Rectangle {
    id: p
    property string key
    property string title
    property bool open: false
    readonly property color value: Theme.t[key]
    property real h: 0
    property real s: 0
    property real v: 0
    function take() { h = Math.max(0, value.hsvHue); s = value.hsvSaturation; v = value.hsvValue }
    function push() { Look.set(key, Qt.hsva(h, s, v, 1)) }
    implicitHeight: open ? 52 + body.height + 12 : 52
    radius: Theme.r(10); color: Theme.alpha(Theme.t.well, 0.55); border.color: open ? Theme.t.hot : Theme.t.hairline
    clip: true
    Item {
        width: parent.width; height: 52
        Rectangle { x: 9; anchors.verticalCenter: parent.verticalCenter; width: 34; height: 34; radius: Theme.r(9); color: p.value; border.color: Qt.darker(p.value, 1.15) }
        Column { x: 53; width: parent.width - 60; anchors.verticalCenter: parent.verticalCenter
            T { kind: "strong"; text: p.title; width: parent.width; elide: Text.ElideRight }
            T { kind: "tiny"; text: p.value.toString() + (Look.draft[p.key] === "" ? ", automatic" : "") } }
        Press { radius: p.radius; name: p.title; onAct: { p.take(); p.open = !p.open } }
    }
    component Bar: Item {
        id: b
        property real at: 0
        property alias grad: r.gradient
        property string name
        signal moved(real v)
        width: parent.width; height: 20
        activeFocusOnTab: true
        Accessible.role: Accessible.Slider; Accessible.name: name
        Keys.onLeftPressed: { moved(Math.max(0, at - 0.01)); Look.settle() }
        Keys.onRightPressed: { moved(Math.min(1, at + 0.01)); Look.settle() }
        Rectangle { id: r; anchors.verticalCenter: parent.verticalCenter; width: parent.width; height: 12; radius: 6; border.color: b.activeFocus ? Theme.t.hot : Theme.t.line }
        Rectangle { x: b.at * (parent.width - 18); width: 18; height: 18; radius: 9; anchors.verticalCenter: parent.verticalCenter; color: "white"; border.color: Theme.t.hot; border.width: 2 }
        MouseArea { anchors.fill: parent; preventStealing: true; cursorShape: Qt.PointingHandCursor; function to(x) { b.moved(Math.max(0, Math.min(1, (x - 9) / (width - 18)))) } onPressed: (e) => to(e.x); onPositionChanged: (e) => to(e.x); onReleased: Look.settle(); onCanceled: Look.settle() }
    }
    Column {
        id: body
        visible: p.open
        x: 10; y: 54; width: parent.width - 20; spacing: 5
        Bar { name: p.title + " hue"; at: p.h; onMoved: (x) => { p.h = Math.min(0.999, x); p.push() }
              grad: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0; color: "#f00" } GradientStop { position: 0.17; color: "#ff0" } GradientStop { position: 0.33; color: "#0f0" } GradientStop { position: 0.5; color: "#0ff" } GradientStop { position: 0.67; color: "#00f" } GradientStop { position: 0.83; color: "#f0f" } GradientStop { position: 1; color: "#f00" } } }
        Bar { name: p.title + " saturation"; at: p.s; onMoved: (x) => { p.s = x; p.push() }
              grad: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0; color: Qt.hsva(p.h, 0, p.v, 1) } GradientStop { position: 1; color: Qt.hsva(p.h, 1, p.v, 1) } } }
        Bar { name: p.title + " brightness"; at: p.v; onMoved: (x) => { p.v = x; p.push() }
              grad: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0; color: "black" } GradientStop { position: 1; color: Qt.hsva(p.h, p.s, 1, 1) } } }
        Field { width: parent.width; text: p.value.toString(); hint: "#rrggbb"; onAccepted: { if (Look.put(p.key, text.trim())) p.take(); else { text = p.value.toString(); Store.say("Type a colour like #f27fab.") } } }
    }
}
