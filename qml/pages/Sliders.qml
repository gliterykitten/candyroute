// SPDX-License-Identifier: GPL-3.0-or-later
// How every slider looks and feels. Saved at once.
import QtQuick
import CandyRoute 1.0
import ".."
import "../controls"

Page {
    id: page
    signal go(string id)
    readonly property var p: Store.prefs
    property real trial: 50
    Card {
        width: parent.width; title: "Try it"; icon: "sliders"; main: true; subtitle: "This slider changes nothing. It is here to try the settings below."
        Slide { width: Math.min(520, parent.width); name: "Trial slider"; step: 0.1; usual: 50; value: page.trial; format: (v) => v.toFixed(1); onMoved: (v) => page.trial = v }
        T { kind: "dim"; width: parent.width; wrapMode: Text.WordWrap
            text: "Drag anywhere on it. " + (page.p.doubleClickReset ? "A double-click puts it back in the middle. " : "") + "With Shift it moves " + page.p.fineFactor + " times finer. After a click, the wheel and the arrow keys move it " + ({ fine: "0.5", normal: "1", coarse: "2" })[page.p.wheelStep] + " % a step." }
    }
    Card {
        width: parent.width; title: "Look"; icon: "heart"
        Opt { title: "Thickness and colours"; text: "These are part of your look."; Row { spacing: 8; Btn { text: "UI Appearance"; icon: "tune"; onClicked: page.go("appearance") } Btn { text: "Colors"; icon: "drop"; onClicked: page.go("colors") } } }
        Opt { last: true; title: "Value bubble"; text: "Shows the value above the slider while you drag it."; Toggle { name: "Value bubble"; checked: page.p.sliderBubble; onToggled: (v) => Store.setPref("sliderBubble", v) } }
    }
    Card {
        width: parent.width; title: "Feel"; icon: "tune"
        Opt { title: "Wheel and arrow-key step"; text: "How far one notch of the wheel or one arrow key moves a slider."
              Segs { model: [{ id: "fine", text: "Fine, 0.5 %" }, { id: "normal", text: "Normal, 1 %" }, { id: "coarse", text: "Coarse, 2 %" }]; current: page.p.wheelStep; onPicked: (id) => Store.setPref("wheelStep", id) } }
        Opt { title: "Finer with Shift"; text: "Holding Shift slows a slider down by this much."
              Segs { model: [{ id: "5", text: "5 times finer" }, { id: "10", text: "10 times finer" }]; current: String(page.p.fineFactor); onPicked: (id) => Store.setPref("fineFactor", Number(id)) } }
        Opt { last: true; title: "Double-click to reset"; text: "A double-click brings a slider's usual value back."; Toggle { name: "Double-click to reset"; checked: page.p.doubleClickReset; onToggled: (v) => Store.setPref("doubleClickReset", v) } }
    }
}
