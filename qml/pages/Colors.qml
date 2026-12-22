// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import CandyRoute 1.0
import ".."
import "../controls"

Studio {
    id: page
    Issues { width: page.cardWidth; subtitle: "Something may be hard to read with these colours" }
    Repeater {
        model: [
            { title: "Accents", sub: "The colours that make CandyRoute pink", icon: "heart", items: [["pink", "Primary", "Filled buttons and selected items"], ["hot", "Accent", "Dots, frames of selected things, progress"], ["baby", "Primary, pale", "Selection and soft tints"], ["lavender", "Secondary", "Small tags"], ["lilac", "Secondary, strong", "The third route in charts"], ["rose", "Warning", "Problems"]] },
            { title: "Background and surfaces", sub: "The window, cards and insets", icon: "layout", items: [["bgTop", "Window, top"], ["bg", "Window, bottom"], ["panel", "Cards"], ["panelHi", "Popups, open lists"], ["well", "Insets and fields"], ["trackBg", "Slider tracks"]] },
            { title: "Text", sub: "Headings, body text and labels", icon: "type", items: [["plum", "Headings"], ["text", "Body text"], ["textSoft", "Soft text"], ["textDim", "Descriptions"], ["textFaint", "Hints"], ["roseText", "Accent text"], ["lilacText", "Secondary text"], ["onAccent", "On primary fills"], ["onStrong", "On strong fills"], ["icon", "Icons"]] },
            { title: "Borders and states", sub: "Lines, pointed at, pressed and focus", icon: "tune", items: [["line", "Borders"], ["lineSoft", "Hairlines"], ["frameColor", "Frames"], ["raised", "Pointed at"], ["pressed", "Pressed"], ["focus", "Focus ring"], ["shadow", "Shadow"]] },
            { title: "Buttons and controls", sub: "Buttons, switches and sliders", icon: "sliders", items: [["buttonBg", "Button"], ["buttonText", "Button text"], ["thumb", "Switch caps"], ["sliderFill", "Slider and switch fill"]] },
            { title: "Charts and bars", sub: "What was measured", icon: "chart", items: [["meterLow", "Bars, start"], ["meterMid", "Bars, middle"], ["meterHigh", "Route in use", "Its line in charts and the end of its bars"], ["meterClip", "Lost packets"]] } ]
        Card {
            id: group
            required property var modelData
            required property int index
            width: page.cardWidth; title: modelData.title; subtitle: modelData.sub; icon: modelData.icon; main: index === 0
            Grid {
                id: g
                width: parent.width; columns: Math.max(1, Math.min(3, Math.floor((width + 8) / 238))); spacing: 8
                Repeater { model: group.modelData.items; ColorPick { required property var modelData; width: Math.floor((g.width - (g.columns - 1) * 8) / g.columns); key: modelData[0]; title: modelData[1]; hint: modelData[2] || "" } }
            }
        }
    }
    Card {
        width: page.cardWidth; title: "Every colour from one"; icon: "drop"; subtitle: "The others are worked out from it, and text stays easy to read."
        Flow { width: parent.width; spacing: 9
            Repeater { model: ["#ff9ec4", "#f27fab", "#ec5f98", "#e0567c", "#f58a8a", "#f2a48c", "#d983cf", "#b98ae0", "#c0548a", "#a83a65"]
                Rectangle { required property var modelData; width: Theme.ctl; height: Theme.ctl; radius: width / 2; color: modelData; border.color: Qt.darker(modelData, 1.15); Press { radius: parent.radius; name: "Colours from " + parent.modelData; onAct: Look.fromColor(parent.modelData, Look.dark) } } }
            Field { width: 130; hint: "#rrggbb"; onAccepted: if (/^#?[0-9a-f]{6}$/i.test(text.trim())) Look.fromColor("#" + text.trim().slice(-6), Look.dark); else if (text.length) Store.say("Type a colour like #f27fab.") }
        }
    }
}
