// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Dialogs
import CandyRoute 1.0
import ".."
import "../controls"

Page {
    id: page
    readonly property var current: { for (const t of Look.themes) if (t.id === Look.theme) return t; return null }
    readonly property bool mine: current !== null && !current.builtin
    property bool sure: false
    onCurrentChanged: { sure = false; nm.text = current ? current.name : "" }
    FileDialog { id: imp; title: "Import a theme"; nameFilters: ["CandyRoute theme (*.json)"]; onAccepted: { const r = Look.importTheme(Store.path(selectedFile)); if (r.ok) Look.load(r.id); Store.say(r.message) } }
    FileDialog { id: exp; title: "Export this look"; fileMode: FileDialog.SaveFile; acceptLabel: "Save"; defaultSuffix: "json"; nameFilters: ["CandyRoute theme (*.json)"]; onAccepted: Store.say(Look.exportTheme("", Store.path(selectedFile)).message) }

    Card {
        width: parent.width; title: "Light or dark"; icon: "drop"; subtitle: "Switches to the last light or dark theme you applied"
        Opt { last: true; title: "Mode"; text: Look.dark ? "Dark backgrounds with light text." : "Light backgrounds with dark text."
              Segs { model: [{ id: "light", text: "Light" }, { id: "dark", text: "Dark" }]; current: Look.dark ? "dark" : "light"; onPicked: (id) => Look.setDark(id === "dark") } }
    }
    Card {
        width: parent.width; title: "Themes"; icon: "heart"; main: true; subtitle: "Click one to preview it. Apply keeps it."
        Grid {
            id: g
            width: parent.width; columns: Math.max(1, Math.min(5, Math.floor((width + 10) / 210))); spacing: 10
            Repeater {
                model: Look.themes
                Rectangle {
                    id: tile
                    required property var modelData
                    readonly property var c: { Look.themes; return Look.themeColors(modelData.id) }
                    readonly property bool on: Look.theme === modelData.id
                    width: Math.floor((g.width - (g.columns - 1) * 10) / g.columns); height: 98 + names.implicitHeight + 10
                    radius: Theme.r(14); color: Theme.t.panel
                    border.color: on ? Theme.t.hot : tm.containsMouse ? Theme.t.line : Theme.t.lineSoft; border.width: on ? 2 : 1
                    Rectangle {      // a little window in this theme
                        x: 10; y: 10; width: parent.width - 20; height: 80; radius: 9; clip: true; border.color: tile.c.line
                        gradient: Gradient { orientation: tile.c.bgAcross ? Gradient.Horizontal : Gradient.Vertical; GradientStop { position: 0; color: tile.c.bgA } GradientStop { position: 1; color: tile.c.bgB } }
                        Image { anchors.fill: parent; anchors.margins: 1; visible: status === Image.Ready; source: tile.c.picture || ""; sourceSize: Qt.size(320, 160); fillMode: Image.PreserveAspectCrop; asynchronous: true; cache: false }
                        Rectangle { x: 1; y: 1; width: 42; height: parent.height - 2; radius: 9; color: Theme.alpha(tile.c.panel, 0.7)
                            Column { x: 7; y: 11; spacing: 6; Repeater { model: [[28, 7], [24, 5], [26, 5], [20, 5]]; Rectangle { required property var modelData; required property int index; width: modelData[0]; height: modelData[1]; radius: height / 2; color: index ? tile.c.lineSoft : tile.c.pink } } } }
                        Rectangle { x: 52; y: 9; width: parent.width - 61; height: parent.height - 18; radius: 9; color: tile.c.panel
                            FrameItem { anchors.fill: parent; kind: tile.c.frame; color: tile.c.frame === "line" ? tile.c.lineSoft : tile.c.frameColor; fill: tile.c.panel; thickness: 1; radius: 9 }
                            Rectangle { x: 13; y: 13; width: 50; height: 6; radius: 3; color: tile.c.text; opacity: 0.85 }
                            Rectangle { x: 13; y: 24; width: parent.width - 44; height: 4; radius: 2; color: tile.c.textDim; opacity: 0.5 }
                            Rectangle { x: 13; y: parent.height - 21; width: parent.width - 26; height: 8; radius: 4; color: tile.c.trackBg
                                Rectangle { width: parent.width * 0.62; height: parent.height; radius: 4; gradient: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0; color: tile.c.pink } GradientStop { position: 1; color: tile.c.hot } } } } }
                    }
                    Column { id: names; x: 12; y: 98; width: parent.width - 24
                        T { kind: "strong"; width: parent.width; elide: Text.ElideRight; text: tile.modelData.name; color: tile.on ? Theme.t.roseText : Theme.t.text }
                        T { kind: "dim"; width: parent.width; elide: Text.ElideRight; text: (tile.modelData.builtin ? "CandyRoute's" : "Yours") + ", " + tile.modelData.base + (tile.on && Look.edited ? ", edited" : "") } }
                    Press { id: tm; radius: tile.radius; name: tile.modelData.name; onAct: Look.load(tile.modelData.id) }
                }
            }
        }
    }
    Card {
        width: parent.width; title: page.current ? page.current.name : "Unsaved theme"; icon: "save"
        subtitle: !page.current ? "This look isn't saved as a theme yet"
                : page.current.builtin ? (Look.edited ? "CandyRoute's theme with your changes. Save them as a theme of your own." : "One of CandyRoute's themes. Duplicate it to make it your own.")
                : Look.edited ? "Your theme, with changes that aren't saved in it yet" : "Your theme"
        Opt { title: "Name"; text: page.mine ? "Press Enter to rename it." : "The name for a new theme."
              Field { id: nm; width: 240; hint: "My theme"; text: page.current ? page.current.name : ""; onAccepted: if (page.mine && text.trim().length) Look.renameTheme(page.current.id, text) } }
        Flow {
            width: parent.width; spacing: 8
            Btn { text: "Save as new theme"; icon: "plus"; primary: !page.mine; onClicked: { const id = Look.saveTheme(nm.text.trim().length ? nm.text : page.current ? page.current.name : "My theme"); Store.say(id.length ? "Saved “" + Look.currentName + "”." : "The theme couldn't be saved.") } }
            Btn { visible: page.mine && Look.edited; text: "Save changes"; icon: "save"; primary: true; onClicked: Store.say(Look.saveToCurrent() ? "Saved." : "The theme couldn't be saved.") }
            Btn { visible: page.mine; text: "Rename"; icon: "pencil"; onClicked: { if (nm.text.trim().length && nm.text !== page.current.name) Look.renameTheme(page.current.id, nm.text); else nm.input.forceActiveFocus() } }
            Btn { visible: page.current !== null; text: "Duplicate"; icon: "copy"; onClicked: { const id = Look.duplicateTheme(page.current.id); if (id.length) Look.load(id) } }
            Btn { visible: page.mine; text: page.sure ? "Really delete" : "Delete"; icon: "trash"; active: page.sure
                  onClicked: { if (!page.sure) { page.sure = true; return } const n = page.current.name; page.sure = false; if (Look.deleteTheme(page.current.id)) Store.say("Deleted “" + n + "”. The look stays until you pick another theme.") } }
            Btn { text: "Original theme"; icon: "candy"; tip: "Preview Candy Pink, as CandyRoute comes"; onClicked: Look.load("candy-pink") }
        }
    }
    Card {
        width: parent.width; title: "Share themes"; icon: "file"; subtitle: "A theme is one small file. A background picture goes inside it."
        Opt { title: "Export"; text: "Saves the look on screen as a theme file."; Btn { text: "Export…"; icon: "save"; onClicked: { exp.selectedFile = Store.saveAs("CandyRoute look.json"); exp.open() } } }
        Opt { last: true; title: "Import"; text: "Adds a theme file to your themes and previews it."; Btn { text: "Import…"; icon: "file"; onClicked: imp.open() } }
    }
}
