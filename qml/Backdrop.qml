// SPDX-License-Identifier: GPL-3.0-or-later
// The window's background: the theme's gradient, a colour, a gradient of
// your own, a pattern or a picture. Drawn once, not while the app is idle.
// Each layer carries the window's opacity itself, so none shows through
// another one.
import QtQuick
import QtQuick.Window
import CandyRoute 1.0

Item {
    id: b
    readonly property string mode: Theme.t.bgMode
    readonly property real a: Theme.windowAlpha
    readonly property bool own: mode === "solid" || mode === "gradient" || mode === "pattern"
    readonly property color upper: mode === "solid" ? Theme.t.bgColor : own ? Theme.t.bgColor2 : Theme.t.bgTop
    readonly property color lower: own ? Theme.t.bgColor : Theme.t.bg
    readonly property string angle: mode === "gradient" || mode === "pattern" ? Theme.t.bgDirection : "vertical"
    readonly property bool shown: mode === "image" && pic.status === Image.Ready
    clip: true
    Rectangle {
        readonly property real diagonal: Math.ceil(Math.hypot(b.width, b.height))
        anchors.centerIn: parent
        width: b.angle === "diagonal" ? diagonal : b.angle === "horizontal" ? parent.height : parent.width
        height: b.angle === "diagonal" ? diagonal : b.angle === "horizontal" ? parent.width : parent.height
        rotation: b.angle === "diagonal" ? -45 : b.angle === "horizontal" ? -90 : 0
        gradient: Gradient { GradientStop { position: 0; color: Theme.alpha(b.upper, b.a) } GradientStop { position: 1; color: Theme.alpha(b.lower, b.a) } }
    }
    Image {
        anchors.fill: parent
        visible: b.mode === "pattern"
        fillMode: Image.Tile
        horizontalAlignment: Image.AlignLeft; verticalAlignment: Image.AlignTop
        opacity: Theme.t.patternStrength / 100 * b.a
        source: visible ? "image://pattern/" + Theme.t.pattern + "/" + Theme.t.pink.toString().slice(-6) + "/" + Theme.t.hot.toString().slice(-6) : ""
    }
    Image {
        id: pic
        readonly property string fill: Theme.t.bgFill
        readonly property string at: Theme.t.bgAlign
        anchors.fill: parent
        visible: b.shown
        source: b.mode === "image" ? Look.backgroundSource : ""
        asynchronous: true; cache: false
        fillMode: fill === "fit" ? Image.PreserveAspectFit : fill === "stretch" ? Image.Stretch : fill === "tile" ? Image.Tile : fill === "center" ? Image.Pad : Image.PreserveAspectCrop
        // decoded at the size of the screen, so resizing the window doesn't decode it again
        sourceSize: fill === "tile" || fill === "center" ? undefined : Qt.size(Math.round(Screen.width * Screen.devicePixelRatio), Math.round(Screen.height * Screen.devicePixelRatio))
        horizontalAlignment: at === "left" ? Image.AlignLeft : at === "right" ? Image.AlignRight : Image.AlignHCenter
        verticalAlignment: at === "top" ? Image.AlignTop : at === "bottom" ? Image.AlignBottom : Image.AlignVCenter
        opacity: Theme.t.bgOpacity / 100 * b.a
    }
    Rectangle { anchors.fill: parent; visible: b.shown && Theme.t.bgScrim > 0; color: Theme.alpha(Theme.t.bg, Theme.t.bgScrim / 100 * b.a) }
    Image {      // the glow in the corner, one soft light
        visible: Theme.t.wash && b.mode !== "image"
        x: parent.width - 520; y: -420; width: 840; height: 840; opacity: b.a
        source: visible ? "image://pattern/glow/" + Theme.t.pink.toString().slice(-6) : ""
    }
}
