// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import CandyRoute 1.0
import ".."
import "../controls"

Studio {
    id: page
    Card {
        width: page.cardWidth; title: "Frame"; subtitle: "Around every card, on every page"; icon: "frame"; main: true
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
                    Rectangle { anchors.fill: parent; radius: Theme.r(12); color: f.on ? Theme.t.baby : fm.containsMouse ? Theme.t.raised : Theme.alpha(Theme.t.well, 0.6); border.color: f.on ? Theme.t.hot : Theme.t.lineSoft; border.width: f.on ? 2 : 1 }
                    Rectangle { x: 14; y: 14; width: parent.width - 28; height: 66; radius: Math.min(Theme.radius, 20); color: Theme.t.panel
                        FrameItem { anchors.fill: parent; kind: f.modelData[0]; color: Theme.t.frameColor; fill: Theme.t.panel; thickness: f.modelData[0] === "line" ? Theme.t.border : Theme.t.frameWidth; radius: parent.radius } }
                    T { anchors.horizontalCenter: parent.horizontalCenter; y: 88; text: f.modelData[1]; font.pixelSize: Theme.fsSmall; font.weight: Font.Medium; color: f.on ? Theme.t.roseText : Theme.t.text }
                    Press { id: fm; radius: Theme.r(12); name: f.modelData[1] + " frame"; onAct: Look.put("frame", f.modelData[0]) }
                }
            }
        }
    }
    Card {
        width: page.cardWidth; title: "Details"; icon: "pencil"
        LookSlide { key: "frameWidth"; title: "Thickness"; unit: " px"; enabled: !Theme.plain; text: Theme.plain ? "A plain line follows Border width in UI Appearance." : "" }
        LookSegs { key: "frameOn"; title: "Where"; choices: [["all", "Every card"], ["main", "Main cards"]] }
        LookToggle { key: "windowFrame"; title: "Frame the whole window"; text: "Draws the same frame around the edge of the window." }
        ColorPick { width: Math.min(300, parent.width); key: "frameColor"; title: "Frame colour" }
    }
}
