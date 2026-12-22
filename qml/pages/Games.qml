// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Window
import CandyRoute 1.0
import ".."
import "../controls"

Item {
    id: page
    signal go(string id)
    property string show: "all"
    property bool adding: false
    readonly property string filter: (Window.window ? Window.window.gameFilter : "").trim().toLowerCase()
    readonly property var list: Library.games.filter(g => (!filter.length || g.name.toLowerCase().indexOf(filter) >= 0)
        && (show === "all" || show === "installed" && g.installed || show === "favorites" && g.favorite || show === "mine" && g.custom))

    Row {
        id: top
        x: 6; y: 4; spacing: 8
        Segs { model: [{ id: "all", text: "All" }, { id: "installed", text: "Installed" }, { id: "favorites", text: "Favourites" }, { id: "mine", text: "Added by you" }]; current: page.show; onPicked: (id) => page.show = id }
        Btn { text: "Add a game"; icon: "plus"; active: page.adding; anchors.verticalCenter: parent.verticalCenter; onClicked: page.adding = !page.adding }
        Btn { icon: "refresh"; tip: "Look for Steam games again"; anchors.verticalCenter: parent.verticalCenter; onClicked: Library.rescan() }
    }
    Card {
        id: add
        visible: page.adding
        anchors.top: top.bottom; anchors.topMargin: Theme.gap; x: 6; width: parent.width - 20
        title: "Add a game"; icon: "plus"; subtitle: "Start the game first, then pick its program below, or type the program's name."
        property var programs: []
        onVisibleChanged: if (visible) programs = Library.runningPrograms()
        Flow {
            width: parent.width; spacing: 8
            Field { id: newName; hint: "Name of the game"; width: 220 }
            Pick { width: 250; model: add.programs; hint: "Running programs"; onPicked: (id) => { newExe.text = id; if (!newName.text.length) newName.text = id.replace(/\.exe$/i, "") } }
            Field { id: newExe; hint: "Program, e.g. game.exe"; width: 220; onAccepted: save.clicked() }
            Btn { id: save; text: "Add"; icon: "check"; primary: true; onClicked: { const e = Library.addGame(newName.text, newExe.text); if (e.length) Store.say(e); else { Store.say(newName.text + " was added."); newName.text = ""; newExe.text = ""; page.adding = false } } }
        }
    }
    GridView {
        id: grid
        anchors.top: page.adding ? add.bottom : top.bottom; anchors.topMargin: Theme.gap; anchors.bottom: parent.bottom
        x: 6; width: parent.width - 14
        readonly property int n: Math.max(2, Math.floor(width / (158 * Theme.t.cardMinWidth / 340)))
        cellWidth: Math.floor(width / n); cellHeight: 218 + Theme.fs
        clip: true; boundsBehavior: Flickable.StopAtBounds
        model: page.list
        delegate: Item {
            id: cell
            required property var modelData
            readonly property bool on: Store.prefs.game === modelData.id
            readonly property bool running: Library.running.indexOf(modelData.id) >= 0
            width: grid.cellWidth; height: grid.cellHeight
            Rectangle {
                anchors.fill: parent; anchors.rightMargin: Theme.gap; anchors.bottomMargin: Theme.gap; anchors.topMargin: 2; anchors.leftMargin: 2
                radius: Theme.radius
                color: hover.hovered ? Theme.t.raised : Theme.alpha(Theme.t.panel, Theme.cardAlpha)
                border.color: cell.on ? Theme.t.hot : Theme.t.lineSoft; border.width: cell.on ? 2 : 1
                Shade {}
                HoverHandler { id: hover }
                Press { radius: parent.radius; name: cell.modelData.name; onAct: { if (Optimizer.state === "idle") { Store.setPref("game", cell.modelData.id); page.go("dashboard") } else Store.say("Stop optimizing before you change the game.") } }
                GameTile { x: 8; y: 8; width: parent.width - 16; height: parent.height - 24 - label.height; game: cell.modelData }
                Tag { visible: cell.running; x: 14; y: 14; text: "Running"; tone: "on" }
                Column {
                    id: label
                    x: 11; width: parent.width - 22; anchors.bottom: parent.bottom; anchors.bottomMargin: 8
                    T { kind: "strong"; text: cell.modelData.name; width: parent.width; elide: Text.ElideRight }
                    T { kind: "tiny"; text: cell.modelData.installed ? "Installed" : cell.modelData.custom ? "Added by you" : cell.modelData.steam ? "Not installed" : "Found when it runs"; width: parent.width; elide: Text.ElideRight }
                }
                Row {
                    anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 12; spacing: 4
                    Btn { visible: hover.hovered || activeFocus; icon: "profile"; tip: "Profile"; onClicked: { if (Optimizer.state === "idle") Store.setPref("game", cell.modelData.id); page.go("profile") } }
                    Btn { visible: hover.hovered || cell.modelData.favorite; icon: cell.modelData.favorite ? "heart-full" : "heart"; tip: cell.modelData.favorite ? "Remove from favourites" : "Add to favourites"; onClicked: Library.setProfile(cell.modelData.id, "favorite", !cell.modelData.favorite) }
                }
            }
        }
        Rectangle { parent: grid; visible: grid.contentHeight > grid.height + 1; anchors.right: parent.right; y: grid.visibleArea.yPosition * grid.height; height: grid.visibleArea.heightRatio * grid.height; width: 4; radius: 2; color: Theme.alpha(Theme.t.hot, 0.45) }
    }
    Column {
        visible: !page.list.length; anchors.centerIn: grid; spacing: 8
        T { anchors.horizontalCenter: parent.horizontalCenter; kind: "title"; text: page.filter.length ? "No game called “" + page.filter + "”" : "Nothing here yet" }
        Btn { anchors.horizontalCenter: parent.horizontalCenter; text: "Add a game"; icon: "plus"; onClicked: page.adding = true }
    }
}
