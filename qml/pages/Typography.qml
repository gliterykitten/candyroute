// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Dialogs
import CandyRoute 1.0
import ".."
import "../controls"

Studio {
    id: page
    readonly property var names: ({ 300: "Light", 400: "Regular", 500: "Medium", 600: "Semibold", 700: "Bold", 800: "Heavy" })
    function weights(key) { return Look.spec(key).options.map(w => [w, names[w]]) }
    FileDialog { id: add; title: "Add a font"; nameFilters: ["Fonts (*.ttf *.otf *.TTF *.OTF)"]; onAccepted: Store.say(Look.importFont(Store.path(selectedFile)).message) }

    Card {
        width: page.cardWidth; title: "Body text"; icon: "type"; main: true; subtitle: "Most of what you read in CandyRoute"
        FontPick { key: "bodyFamily" }
        LookSlide { key: "bodySize"; title: "Size"; unit: " px"; text: "Headings grow with it." }
        LookSegs { key: "bodyWeight"; title: "Weight"; last: true; choices: page.weights(key); text: "Titles of settings are drawn a step heavier." }
    }
    Card {
        width: page.cardWidth; title: "Headings"; icon: "type"; subtitle: "Page and card titles, and measured numbers"
        FontPick { key: "headingFamily" }
        LookSegs { key: "headingWeight"; title: "Weight"; choices: page.weights(key) }
        LookSlide { key: "headingScale"; title: "Heading size"; unit: " %"; last: true; text: "How big they are next to body text." }
    }
    Card {
        width: page.cardWidth; title: "Buttons and controls"; icon: "sliders"; subtitle: "Buttons, lists and choices like this one"
        FontPick { key: "buttonFamily" }
        LookSlide { key: "buttonSize"; title: "Button size"; unit: " px" }
        LookSegs { key: "buttonWeight"; title: "Weight"; last: true; choices: page.weights(key) }
    }
    Card {
        width: page.cardWidth; title: "Labels and descriptions"; icon: "info"; subtitle: "Captions, tags and small text"
        FontPick { key: "labelFamily" }
        LookSlide { key: "labelSize"; title: "Label size"; unit: " px" }
        LookSegs { key: "labelWeight"; title: "Weight"; last: true; choices: page.weights(key) }
    }
    Card {
        width: page.cardWidth; title: "Your fonts"; icon: "plus"; subtitle: "Fonts installed on your computer are already in the lists. A .ttf or .otf file added here is used only in CandyRoute."
        Opt { title: "Add a font"; text: "CandyRoute keeps its own copy, so the file can move afterwards."; last: !Look.importedFonts.length; Btn { text: "Add font…"; icon: "plus"; onClicked: add.open() } }
        Repeater { model: Look.importedFonts
            Opt { required property var modelData; required property int index; last: index === Look.importedFonts.length - 1; title: modelData.families.join(", "); text: modelData.file; Btn { text: "Remove"; icon: "trash"; onClicked: Look.removeFont(modelData.file) } } }
    }
    side: Card {
        width: parent.width; title: "Sample"; icon: "type"
        T { kind: "hero"; text: "Heading"; width: parent.width; elide: Text.ElideRight }
        T { width: parent.width; wrapMode: Text.WordWrap; text: "The quick brown fox jumps over the lazy dog." }
        T { kind: "button"; width: parent.width; wrapMode: Text.WordWrap; text: "BUTTON, Button, 0123456789" }
        T { kind: "dim"; width: parent.width; wrapMode: Text.WordWrap; text: "A label or description, smaller and quieter." }
    }
}
