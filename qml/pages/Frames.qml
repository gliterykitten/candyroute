// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import CandyRoute 1.0
import ".."
import "../controls"

Page {
    id: page
    Card {
        width: parent.width; title: "Frame"; icon: "frame"; main: true
        Grid {
            id: g
            width: parent.width; columns: Math.max(2, Math.floor((width + 12) / 168)); spacing: 12
            Repeater {
                model: [["line", "Line"], ["double", "Double"], ["stitched", "Stitched"], ["pearls", "Pearls"], ["lace", "Lace"], ["ribbon", "Ribbon"], ["glow", "Glow"], ["none", "None"]]
                Item {
                    id: f
                    required property var modelData
                    readonly property bool on: Theme.t.frame === modelData[0]
                    width: Math.floor((g.width - (g.columns - 1) * 12) / g.columns); height: 116
                    Rectangle { anchors.fill: parent; radius: Theme.r(12); color: f.on ? Theme.t.blush : fm.containsMouse ? Theme.t.hover : Theme.alpha(Theme.t.well, 0.6); border.color: f.on ? Theme.t.hot : Theme.t.hairline; border.width: f.on ? 2 : 1 }
                    Rectangle { x: 14; y: 14; width: parent.width - 28; height: 66; radius: Math.min(Theme.radius, 20); color: Theme.t.card
                        FrameItem { anchors.fill: parent; kind: f.modelData[0]; color: Theme.t.frameColor; fill: Theme.t.card; thickness: Theme.t.frameWidth; radius: parent.radius } }
                    T { anchors.horizontalCenter: parent.horizontalCenter; y: 88; text: f.modelData[1]; font.pixelSize: Theme.fsSmall; font.weight: Font.Medium; color: f.on ? Theme.t.accentText : Theme.t.text }
                    Press { id: fm; radius: Theme.r(12); name: f.modelData[1] + " frame"; onAct: Look.put("frame", f.modelData[0]) }
                }
            }
        }
    }
    Card {
        width: parent.width; title: "Details"; icon: "pencil"
        LookSlide { key: "frameWidth"; title: "Thickness"; unit: " px" }
        LookSegs { key: "frameOn"; title: "Where"; choices: [["all", "Every card"], ["main", "Main cards"]] }
        LookToggle { key: "windowFrame"; title: "Frame the whole window"; text: "Draws the same frame around the edge of the window." }
        Item { width: parent.width; height: fc.height + 12; ColorPick { id: fc; y: 6; width: Math.min(300, parent.width); key: "frameColor"; title: "Frame colour" }
               Btn { x: fc.width + 10; y: 6 + (52 - height) / 2; text: "Automatic"; enabled: Look.draft.frameColor !== ""; onClicked: Look.put("frameColor", "") } }
    }
    Card {
        width: parent.width; title: "Shape"; icon: "layout"
        LookSlide { key: "radius"; title: "Roundedness"; unit: " px"; text: "0 gives square corners everywhere." }
        LookSlide { key: "shadow"; title: "Shadows"; unit: " %"; last: true }
    }
}
