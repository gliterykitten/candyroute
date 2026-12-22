// SPDX-License-Identifier: GPL-3.0-or-later
// The window's background: the theme's gradient, a colour, a gradient of
// your own, a pattern or a picture. Drawn once, not while the app is idle.
import QtQuick
import CandyRoute 1.0

Item {
    id: b
    readonly property string mode: Theme.t.back
    readonly property bool own: mode === "solid" || mode === "gradient" || mode === "pattern"
    readonly property color upper: own ? Theme.t.backA : Theme.t.windowTop
    readonly property color lower: mode === "solid" ? upper : own ? Theme.t.backB : Theme.t.window
    readonly property string angle: own ? Theme.t.backAngle : "down"
    opacity: Theme.windowAlpha
    clip: true
    Rectangle {
        readonly property real diagonal: Math.hypot(b.width, b.height)
        anchors.centerIn: parent
        width: b.angle === "corner" ? diagonal : b.angle === "across" ? parent.height : parent.width
        height: b.angle === "corner" ? diagonal : b.angle === "across" ? parent.width : parent.height
        rotation: b.angle === "corner" ? -45 : b.angle === "across" ? -90 : 0
        gradient: Gradient { GradientStop { position: 0; color: b.upper } GradientStop { position: 1; color: b.lower } }
    }
    Image {
        anchors.fill: parent
        visible: b.mode === "pattern"
        fillMode: Image.Tile
        horizontalAlignment: Image.AlignLeft; verticalAlignment: Image.AlignTop
        opacity: Theme.t.patternStrength / 100
        source: visible ? "image://pattern/" + Theme.t.pattern + "/" + Theme.t.pink.toString().slice(-6) + "/" + Theme.t.hot.toString().slice(-6) : ""
    }
    Image {
        id: pic
        anchors.fill: parent
        visible: b.mode === "picture" && status === Image.Ready
        source: b.mode === "picture" ? Look.picture : ""
        asynchronous: true
        fillMode: Image.PreserveAspectCrop
        sourceSize.width: 2560
    }
    Rectangle { anchors.fill: parent; visible: pic.visible; color: Theme.alpha(Theme.t.window, Theme.t.pictureVeil / 100) }
}
