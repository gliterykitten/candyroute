// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Dialogs
import CandyRoute 1.0
import ".."
import "../controls"

Page {
    id: page
    property string deleting: ""
    FileDialog { id: imp; title: "Import a theme"; nameFilters: ["CandyRoute theme (*.json)"]; onAccepted: Store.say(Look.importTheme(selectedFile) || "The theme was imported.") }
    FileDialog { id: exp; title: "Export this look"; fileMode: FileDialog.SaveFile; defaultSuffix: "json"; nameFilters: ["CandyRoute theme (*.json)"]; onAccepted: Store.say(Look.exportTheme(selectedFile) || "The theme was exported.") }
    Card {
        width: parent.width; title: "Themes"; icon: "heart"; main: true; subtitle: "Colours and a frame to match. Your layout and text stay."
        extra: Segs { model: [{ id: "light", text: "Light" }, { id: "dark", text: "Dark" }]; current: Look.dark ? "dark" : "light"; onPicked: (id) => Look.setDark(id === "dark") }
        Grid {
            id: g
            width: parent.width; columns: Math.max(1, Math.floor((width + 12) / 200)); spacing: 12
            Repeater {
                model: Look.themes
                Item {
                    id: tile
                    required property var modelData
                    readonly property var c: modelData.colors
                    readonly property bool on: Look.theme === modelData.id
                    width: Math.floor((g.width - (g.columns - 1) * 12) / g.columns); height: 142
                    Rectangle {
                        width: parent.width; height: 112; radius: Theme.r(12)
                        gradient: Gradient { GradientStop { position: 0; color: tile.c.windowTop } GradientStop { position: 1; color: tile.c.window } }
                        border.color: tile.on ? Theme.t.hot : tm.containsMouse ? Theme.t.pink : Theme.t.hairline; border.width: tile.on ? 2 : 1
                        Rectangle { x: 14; y: 14; width: parent.width - 28; height: parent.height - 28; radius: 9; color: tile.c.card
                            FrameItem { anchors.fill: parent; kind: tile.modelData.frame; color: tile.c.frameColor; fill: tile.c.card; thickness: 1; radius: 9 }
                            Rectangle { x: 16; y: 17; width: parent.width * 0.4; height: 7; radius: 3.5; color: tile.c.text }
                            Rectangle { x: 16; y: 31; width: parent.width * 0.6; height: 5; radius: 2.5; color: tile.c.track }
                            Rectangle { x: 16; y: 47; width: (parent.width - 32) * 0.62; height: 11; radius: 5.5; color: tile.c.hot }
                            Rectangle { x: 19 + (parent.width - 32) * 0.62; y: 47; width: (parent.width - 32) * 0.38 - 3; height: 11; radius: 5.5; color: tile.c.track }
                            Rectangle { width: 22; height: 14; radius: 7; anchors.right: parent.right; anchors.rightMargin: 14; y: 14; color: tile.c.pink } }
                    }
                    T { y: 118; width: parent.width - 34; elide: Text.ElideRight; kind: "strong"; text: tile.modelData.name; color: tile.on ? Theme.t.accentText : Theme.t.text }
                    Press { id: tm; radius: Theme.r(12); name: tile.modelData.name; onAct: Look.load(tile.modelData.id) }
                    Btn { visible: !tile.modelData.builtin; anchors.right: parent.right; anchors.bottom: parent.bottom; icon: "trash"; text: page.deleting === tile.modelData.id ? "Really delete" : ""; tip: "Delete"
                          onClicked: page.deleting === tile.modelData.id ? Look.deleteTheme(tile.modelData.id) : page.deleting = tile.modelData.id }
                }
            }
        }
    }
    Card {
        width: parent.width; title: "A theme from one colour"; icon: "drop"; subtitle: "Every other colour is worked out from it, and text stays easy to read."
        Flow { width: parent.width; spacing: 9
            Repeater { model: ["#ff9ec4", "#f27fab", "#ec5f98", "#e0567c", "#f58a8a", "#f2a48c", "#d983cf", "#b98ae0", "#c0548a", "#a83a65"]
                Rectangle { required property var modelData; width: Theme.ctl; height: Theme.ctl; radius: width / 2; color: modelData; border.color: Qt.darker(modelData, 1.15); Press { radius: parent.radius; name: "Theme from " + parent.modelData; onAct: Look.fromColor(parent.modelData, Look.dark) } } }
            Field { width: 130; hint: "#rrggbb"; onAccepted: if (/^#[0-9a-f]{6}$/i.test(text.trim())) Look.fromColor(text.trim(), Look.dark); else if (text.length) Store.say("Type a colour like #f27fab.") }
        }
    }
    Card {
        width: parent.width; title: "Your own"; icon: "save"; subtitle: "Saves everything about the look, layout included."
        Flow { width: parent.width; spacing: 8
            Field { id: nm; hint: "Name of the theme"; onAccepted: sv.clicked() }
            Btn { id: sv; text: "Save as new"; icon: "save"; primary: true; enabled: nm.text.trim().length > 0; onClicked: { if (Look.saveTheme(nm.text).length) { nm.text = ""; Look.apply() } else Store.say("The theme couldn't be saved.") } }
            Btn { text: "Import"; icon: "file"; onClicked: imp.open() }
            Btn { text: "Export"; icon: "save"; onClicked: exp.open() } }
    }
}
