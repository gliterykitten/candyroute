// SPDX-License-Identifier: GPL-3.0-or-later
// A live sample of the look, made of the app's real controls, so it shows
// what every page will look like.
import QtQuick
import CandyRoute 1.0
import ".."

Card {
    id: pv
    title: "Preview"; icon: "sparkle"
    subtitle: Look.dirty ? "How CandyRoute looks with your changes" : "How CandyRoute looks now"
    property real demo: 62
    property bool on: true
    property string seg: "b"
    T { kind: "page"; width: parent.width; elide: Text.ElideRight; text: "Hello, this is your look" }
    T { width: parent.width; wrapMode: Text.WordWrap; text: "Body text reads like this. Every page uses the same fonts, colours and shapes." }
    T { kind: "dim"; width: parent.width; wrapMode: Text.WordWrap; text: "Labels and descriptions look like this." }
    Flow {
        width: parent.width; spacing: 8
        Btn { text: "Main"; primary: true; icon: "check" }
        Btn { text: "Button"; icon: "sparkle" }
        Btn { text: "Selected"; active: true }
        Row { height: Theme.ctl; spacing: 8; Tag { text: "Tag"; anchors.verticalCenter: parent.verticalCenter } Tag { text: "In use"; tone: "on"; anchors.verticalCenter: parent.verticalCenter } Tag { text: "Problem"; tone: "alert"; anchors.verticalCenter: parent.verticalCenter } }
        Toggle { name: "Sample switch"; checked: pv.on; onToggled: (v) => pv.on = v }
        Segs { model: [{ id: "a", text: "One" }, { id: "b", text: "Two" }, { id: "c", text: "Three" }]; current: pv.seg; maxWidth: parent.width; onPicked: (id) => pv.seg = id }
    }
    Field { width: Math.min(230, parent.width); hint: "A hint in a field" }
    Slide { width: parent.width; name: "Preview slider"; value: pv.demo; usual: 62; format: (v) => Math.round(v) + " %"; onMoved: (v) => pv.demo = v }
    Row {
        width: parent.width; spacing: 10
        T { id: bl; kind: "dim"; color: Theme.t.textSoft; text: "Bars"; anchors.verticalCenter: parent.verticalCenter }
        Level { width: (parent.width - bl.width - 20) * 0.7; value: 0.82; anchors.verticalCenter: parent.verticalCenter }
        Level { width: (parent.width - bl.width - 20) * 0.3; value: 0.5; bad: true; anchors.verticalCenter: parent.verticalCenter }
    }
    Rectangle {      // the colours of states you would have to click for
        width: parent.width; height: states.height + 16; radius: Theme.r(10); color: Theme.t.panelHi; border.color: Theme.t.focus; border.width: Theme.line
        Row { id: states; x: 8; y: 8; spacing: 6
            Repeater { model: [["Pointed at", Theme.t.raised], ["Pressed", Theme.t.pressed]]
                Rectangle { required property var modelData; width: sl.implicitWidth + 16; height: sl.implicitHeight + 8; radius: Theme.r(7); color: modelData[1]; T { id: sl; anchors.centerIn: parent; kind: "tiny"; text: parent.modelData[0] } } }
            Rectangle { width: wl.implicitWidth + 16; height: wl.implicitHeight + 8; radius: Theme.r(7); color: Theme.t.lilac; T { id: wl; anchors.centerIn: parent; kind: "tiny"; color: Theme.t.onStrong; text: "Strong" } } }
    }
    Opt { last: true; enabled: false; title: "A setting that's turned off"; text: "Unavailable things are drawn faded."; Toggle { name: "Sample off" } }
}
