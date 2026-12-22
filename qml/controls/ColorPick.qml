// SPDX-License-Identifier: GPL-3.0-or-later
// One colour of the look: a swatch, its name and value. A click opens the
// picker: saturation across, brightness down, a hue strip and a box for the
// exact value (#rrggbb, or #aarrggbb to see through it). Colours that follow
// another one can be automatic. The window follows while you drag; letting
// go makes it one undo step.
import QtQuick
import QtQuick.Window
import CandyRoute 1.0
import ".."

Rectangle {
    id: p
    property string key
    property string title
    property string hint: ""
    readonly property color value: Theme.t[key]
    readonly property bool follows: Look.spec(key).link.length > 0
    readonly property bool automatic: Look.draft[key] === ""
    implicitWidth: 230; implicitHeight: Math.max(Theme.ctl + 14, words.implicitHeight + 10)
    radius: Theme.r(10)
    color: m.containsMouse || sheet.visible ? Theme.t.raised : Theme.alpha(Theme.t.panelHi, 0.7)
    border.color: sheet.visible ? Theme.t.focus : Theme.t.lineSoft; border.width: Theme.line
    Behavior on color { ColorAnimation { duration: Theme.quick } }
    Rectangle { id: sw; x: 8; anchors.verticalCenter: parent.verticalCenter; width: Theme.ctl - 2; height: width; radius: Theme.r(8); color: p.value; border.color: Theme.alpha(Theme.t.text, 0.18) }
    Column { id: words; anchors.left: sw.right; anchors.leftMargin: 10; anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter
        T { kind: "strong"; text: p.title; width: parent.width; elide: Text.ElideRight }
        T { kind: "tiny"; width: parent.width; elide: Text.ElideRight; text: (p.automatic ? "Automatic, " : "") + p.value.toString() } }
    Press { id: m; radius: p.radius; name: p.title; onAct: sheet.visible ? sheet.close() : sheet.open() }
    Tip { text: p.hint; shown: m.containsMouse && !sheet.visible }

    MouseArea {      // covers the window while open, so a click elsewhere closes it
        id: sheet
        property real h: 0
        property real s: 0
        property real v: 1
        property point at
        function take() { const c = p.value; if (c.hsvHue >= 0) h = c.hsvHue; s = c.hsvSaturation; v = c.hsvValue; hex.text = c.toString() }
        function push() { const c = Qt.hsva(h, s, v, p.value.a); Look.set(p.key, c.toString()); hex.text = c.toString() }
        function open() {
            const top = p.Window.contentItem
            parent = top; take()
            const o = p.mapToItem(top, 0, 0), below = o.y + p.height + 4
            at = Qt.point(Math.max(8, Math.min(o.x, top.width - box.width - 8)), below + box.height > top.height - 8 ? Math.max(8, o.y - box.height - 4) : below)
            visible = true; forceActiveFocus()
        }
        function close() { visible = false; Look.settle(); m.forceActiveFocus() }
        visible: false; anchors.fill: parent; z: 900
        onClicked: close()
        onWheel: (w) => w.accepted = true
        Keys.onEscapePressed: close()
        Connections { target: Look; enabled: sheet.visible; function onStateChanged() { if (!sv.pressed && !hue.pressed) sheet.take() } }
        Rectangle {
            id: box
            x: sheet.at.x; y: sheet.at.y; width: 256; height: inside.height + 24
            radius: Theme.r(14); color: Theme.t.panelHi; border.color: Theme.t.line
            Shade { radius: parent.radius }
            MouseArea { anchors.fill: parent }
            Column {
                id: inside
                x: 12; y: 12; width: parent.width - 24; spacing: 10
                T { kind: "title"; text: p.title; width: parent.width; elide: Text.ElideRight }
                Rectangle {
                    width: parent.width; height: 140; radius: 8; color: Qt.hsva(sheet.h, 1, 1, 1)
                    activeFocusOnTab: true
                    Accessible.role: Accessible.Slider; Accessible.name: p.title + " saturation and brightness"
                    Keys.onPressed: (e) => { const d = { [Qt.Key_Left]: [-1, 0], [Qt.Key_Right]: [1, 0], [Qt.Key_Up]: [0, 1], [Qt.Key_Down]: [0, -1] }[e.key]; if (!d) return
                                             sheet.s = Math.max(0, Math.min(1, sheet.s + d[0] * 0.02)); sheet.v = Math.max(0, Math.min(1, sheet.v + d[1] * 0.02)); sheet.push(); Look.settle(); e.accepted = true }
                    Rectangle { anchors.fill: parent; radius: 8; gradient: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0; color: "white" } GradientStop { position: 1; color: Qt.rgba(1, 1, 1, 0) } } }
                    Rectangle { anchors.fill: parent; radius: 8; gradient: Gradient { GradientStop { position: 0; color: Qt.rgba(0, 0, 0, 0) } GradientStop { position: 1; color: "black" } } }
                    Rectangle { visible: parent.activeFocus; anchors.fill: parent; anchors.margins: -3; radius: 11; color: "transparent"; border.color: Theme.t.focus; border.width: 2 }
                    Rectangle { x: sheet.s * parent.width - 7; y: (1 - sheet.v) * parent.height - 7; width: 14; height: 14; radius: 7; color: Qt.hsva(sheet.h, sheet.s, sheet.v, 1); border.color: "white"; border.width: 2
                                Rectangle { anchors.fill: parent; anchors.margins: -1; radius: 8; color: "transparent"; border.color: Qt.rgba(0, 0, 0, 0.35) } }
                    MouseArea { id: sv; property string name: p.title + " shade"; anchors.fill: parent; preventStealing: true; cursorShape: Qt.CrossCursor
                                function to(e) { sheet.s = Math.max(0, Math.min(1, e.x / width)); sheet.v = Math.max(0, Math.min(1, 1 - e.y / height)); sheet.push() }
                                onPressed: (e) => to(e); onPositionChanged: (e) => to(e); onReleased: Look.settle(); onCanceled: Look.settle() }
                }
                Rectangle {
                    width: parent.width; height: 14; radius: 7
                    activeFocusOnTab: true
                    Accessible.role: Accessible.Slider; Accessible.name: p.title + " hue"
                    Keys.onLeftPressed: { sheet.h = Math.max(0, sheet.h - 0.01); sheet.push(); Look.settle() }
                    Keys.onRightPressed: { sheet.h = Math.min(0.999, sheet.h + 0.01); sheet.push(); Look.settle() }
                    gradient: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0; color: "#f00" } GradientStop { position: 0.167; color: "#ff0" } GradientStop { position: 0.333; color: "#0f0" } GradientStop { position: 0.5; color: "#0ff" } GradientStop { position: 0.667; color: "#00f" } GradientStop { position: 0.833; color: "#f0f" } GradientStop { position: 1; color: "#f00" } }
                    Rectangle { visible: parent.activeFocus; anchors.fill: parent; anchors.margins: -3; radius: 10; color: "transparent"; border.color: Theme.t.focus; border.width: 2 }
                    Rectangle { x: sheet.h * parent.width - 4; y: -2; width: 8; height: 18; radius: 4; color: "white"; border.color: Qt.rgba(0, 0, 0, 0.35) }
                    MouseArea { id: hue; property string name: p.title + " hue"; anchors.fill: parent; anchors.margins: -4; preventStealing: true; cursorShape: Qt.PointingHandCursor
                                function to(e) { sheet.h = Math.max(0, Math.min(0.999, (e.x - 4) / (width - 8))); sheet.push() }
                                onPressed: (e) => to(e); onPositionChanged: (e) => to(e); onReleased: Look.settle(); onCanceled: Look.settle() }
                }
                Row { spacing: 8
                    Rectangle { width: Theme.ctl; height: width; radius: Theme.r(8); color: p.value; border.color: Theme.alpha(Theme.t.text, 0.18) }
                    Field { id: hex; width: 140; hint: "#rrggbb"; onAccepted: { const t = text.trim(); if (!Look.put(p.key, t.startsWith("#") ? t : "#" + t)) Store.say("Type a colour like #f27fab."); sheet.take() } } }
                Row { spacing: 6
                    Btn { visible: p.follows; text: "Automatic"; active: p.automatic; tip: "Follow the colour it is based on"; onClicked: { Look.put(p.key, ""); sheet.take() } }
                    Btn { visible: !p.follows; text: "Default"; tip: "Candy Pink's colour"; onClicked: { Look.put(p.key, Look.spec(p.key).def); sheet.take() } }
                    Btn { text: "Done"; primary: true; onClicked: sheet.close() } }
            }
        }
    }
}
