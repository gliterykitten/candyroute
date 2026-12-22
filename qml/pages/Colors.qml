// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import CandyRoute 1.0
import ".."
import "../controls"

Page {
    id: page
    Repeater {
        model: [
            { title: "Accents", icon: "heart", items: [["pink", "Primary"], ["hot", "Accent"], ["blush", "Pale primary"], ["second", "Second accent"], ["alert", "Warnings"], ["frameColor", "Frames"]] },
            { title: "Surfaces", icon: "layout", items: [["windowTop", "Window, top"], ["window", "Window, bottom"], ["card", "Cards"], ["well", "Fields"], ["hover", "Pointed at"], ["press", "Pressed"], ["track", "Tracks"], ["line", "Borders"], ["hairline", "Fine lines"], ["shade", "Shadows"]] },
            { title: "Text", icon: "pencil", items: [["heading", "Headings"], ["text", "Text"], ["soft", "Soft text"], ["dim", "Descriptions"], ["accentText", "Accent text"], ["onPink", "On primary"], ["icon", "Icons"]] } ]
        Card {
            id: group
            required property var modelData
            required property int index
            width: page.innerWidth; title: modelData.title; icon: modelData.icon; main: index === 0
            Grid {
                id: g
                width: parent.width; columns: Math.max(1, Math.floor((width + 10) / 236)); spacing: 10
                Repeater { model: group.modelData.items; ColorPick { required property var modelData; width: Math.floor((g.width - (g.columns - 1) * 10) / g.columns); key: modelData[0]; title: modelData[1] } }
            }
        }
    }
    T { width: page.innerWidth; wrapMode: Text.WordWrap; readonly property real c: Look.contrast(Theme.t.text, Theme.t.card); readonly property real d: Look.contrast(Theme.t.dim, Theme.t.card)
        color: Math.min(c, d) < 4.5 ? Theme.t.alert : Theme.t.dim; font.pixelSize: Theme.fsSmall
        text: Math.min(c, d) < 4.5 ? "Text and cards are close in brightness (contrast " + Math.min(c, d).toFixed(1) + "). 4.5 or more is easy to read." : "Text is easy to read on your cards (contrast " + Math.min(c, d).toFixed(1) + ")." }
}
