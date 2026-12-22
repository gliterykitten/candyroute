// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Dialogs
import CandyRoute 1.0
import ".."
import "../controls"

Page {
    id: page
    readonly property string mode: Theme.t.back
    FileDialog { id: pick; title: "Choose a picture"; nameFilters: ["Pictures (*.png *.jpg *.jpeg *.webp)"]; onAccepted: { const e = Look.setPicture(selectedFile); if (e.length) Store.say(e) } }
    Card {
        width: parent.width; title: "Background"; icon: "image"; main: true
        LookSegs { key: "back"; title: "Kind"; last: page.mode === "theme"; choices: [["theme", "Theme"], ["solid", "One colour"], ["gradient", "Gradient"], ["pattern", "Pattern"], ["picture", "Picture"]] }
        LookSegs { visible: page.mode === "gradient" || page.mode === "pattern"; key: "backAngle"; title: "Direction"; choices: [["down", "Down"], ["across", "Across"], ["corner", "Corner"]] }
        Flow {
            visible: page.mode === "solid" || page.mode === "gradient" || page.mode === "pattern"
            width: parent.width; spacing: 10
            ColorPick { width: 250; key: "backA"; title: page.mode === "solid" ? "Colour" : "First colour" }
            ColorPick { visible: page.mode !== "solid"; width: 250; key: "backB"; title: "Second colour" }
        }
        LookSegs { visible: page.mode === "pattern"; key: "pattern"; title: "Pattern"; choices: [["hearts", "Hearts"], ["dots", "Dots"], ["gingham", "Gingham"], ["stripes", "Stripes"], ["candies", "Candies"]] }
        LookSlide { visible: page.mode === "pattern"; key: "patternStrength"; title: "Strength"; unit: " %"; last: true }
        Opt { visible: page.mode === "picture"; title: "Picture"; text: Look.picture.toString().length ? "CandyRoute keeps its own copy." : "None chosen yet."; Btn { text: "Choose…"; icon: "image"; primary: !Look.picture.toString().length; onClicked: pick.open() } }
        LookSlide { visible: page.mode === "picture"; key: "pictureVeil"; title: "Veil"; unit: " %"; last: true; text: "A layer of the window colour, so text stays readable." }
    }
}
