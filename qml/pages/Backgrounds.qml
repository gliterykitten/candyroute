// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Dialogs
import CandyRoute 1.0
import ".."
import "../controls"

Studio {
    id: page
    readonly property string mode: Theme.t.bgMode
    property var pictures: []
    function search() { pictures = Look.findPictures(24) }
    function use(path) { const r = Look.setBackgroundImage(path); if (!r.ok) Store.say(r.message) }
    onModeChanged: if (mode === "image" && !pictures.length) search()
    Component.onCompleted: if (mode === "image") search()
    FileDialog { id: pick; title: "Choose a picture"; nameFilters: ["Pictures (*.png *.jpg *.jpeg *.webp *.bmp *.gif)"]; onAccepted: page.use(Store.path(selectedFile)) }

    DropArea {      // a picture from the file manager, anywhere on this page
        id: drop
        parent: page; anchors.fill: parent; z: 5
        keys: ["text/uri-list"]
        onEntered: (d) => d.accepted = d.hasUrls
        onDropped: (d) => { const u = d.urls.find(x => x.toString().startsWith("file://")); if (u) page.use(Store.path(u)); else Store.say("Drop a picture from this computer.") }
        Rectangle { anchors.fill: parent; anchors.margins: 4; visible: drop.containsDrag; radius: Theme.r(16); color: Theme.alpha(Theme.t.pink, 0.55); border.color: Theme.t.hot; border.width: 2
                    T { anchors.centerIn: parent; kind: "title"; text: "Drop the picture to use it as your background" } }
    }
    Issues { width: page.cardWidth; subtitle: "Raise the readability layer, or the card opacity in Effects, if text is hard to read" }
    Card {
        width: page.cardWidth; title: "Background"; icon: "image"; main: true; subtitle: "What is behind the sidebar and the cards"
        LookSegs { key: "bgMode"; title: "Show"; last: page.mode === "theme"; choices: [["theme", "Theme colours"], ["solid", "One colour"], ["gradient", "Gradient"], ["pattern", "Pattern"], ["image", "Picture"]]
                   text: ({ theme: "The gradient of the theme's window colours.", solid: "One flat colour.", gradient: "Two colours of your choice.", pattern: "A sweet pattern over two colours.", image: "A picture from your computer." })[page.mode] }
        Grid {
            id: two
            visible: page.mode === "solid" || page.mode === "gradient" || page.mode === "pattern"
            width: parent.width; columns: width > 500 && page.mode !== "solid" ? 2 : 1; spacing: 8
            ColorPick { visible: page.mode !== "solid"; width: (two.width - (two.columns - 1) * 8) / two.columns; key: "bgColor2"; title: "From" }
            ColorPick { width: (two.width - (two.columns - 1) * 8) / two.columns; key: "bgColor"; title: page.mode === "solid" ? "Colour" : "To" }
        }
        LookSegs { visible: page.mode === "gradient" || page.mode === "pattern"; key: "bgDirection"; title: "Direction"; last: page.mode === "gradient"; choices: [["vertical", "Down"], ["horizontal", "Across"], ["diagonal", "Corner to corner"]] }
        LookSegs { visible: page.mode === "pattern"; key: "pattern"; title: "Pattern"; choices: [["hearts", "Hearts"], ["dots", "Dots"], ["gingham", "Gingham"], ["stripes", "Stripes"], ["candies", "Candies"]] }
        LookSlide { visible: page.mode === "pattern"; key: "patternStrength"; title: "Strength"; unit: " %"; last: true }

        Opt {
            visible: page.mode === "image"; title: "Picture"
            text: !Look.draft.bgImage.length ? "Pick one below, drop one here, or choose a file. PNG, JPEG, WebP, BMP or GIF." : Look.backgroundBusy ? "Preparing the picture…"
                : Look.backgroundSource.toString().length ? "CandyRoute keeps its own copy, so the file can move afterwards." : "The picture can't be read. Choose another one."
            Row { spacing: 10
                Rectangle { visible: now.status === Image.Ready; width: 72; height: 44; radius: Theme.r(8); color: Theme.t.well; border.color: Theme.t.line; anchors.verticalCenter: parent.verticalCenter
                            Image { id: now; anchors.fill: parent; anchors.margins: 1; source: page.mode === "image" ? Look.backgroundSource : ""; sourceSize: Qt.size(144, 88); fillMode: Image.PreserveAspectCrop; asynchronous: true; cache: false } }
                Btn { text: Look.draft.bgImage.length ? "Choose another…" : "Choose…"; icon: "image"; anchors.verticalCenter: parent.verticalCenter; onClicked: pick.open() } }
        }
        Column {
            visible: page.mode === "image"; width: parent.width; spacing: 8
            Opt { last: true; title: "Your pictures"; text: page.pictures.length ? "From Pictures, Downloads and Desktop, newest first" : "None found in Pictures, Downloads or Desktop. Choose a file, or drop a picture on this page."; Btn { text: "Look again"; icon: "refresh"; onClicked: page.search() } }
            Flow { width: parent.width; spacing: 8; visible: page.pictures.length > 0
                Repeater { model: page.pictures
                    Rectangle { id: shot; required property string modelData; required property int index; width: 128; height: 80; radius: Theme.r(10); color: Theme.t.well; border.color: sm.containsMouse ? Theme.t.hot : Theme.t.line; border.width: sm.containsMouse ? 2 : 1
                        Image { anchors.fill: parent; anchors.margins: 2; source: Store.address(shot.modelData); sourceSize: Qt.size(256, 160); fillMode: Image.PreserveAspectCrop; asynchronous: true; cache: false }
                        Press { id: sm; radius: shot.radius; name: "Picture " + (shot.index + 1); onAct: page.use(shot.modelData) }
                        Tip { text: shot.modelData.split("/").pop(); shown: sm.containsMouse } } } }
        }
        LookSegs { visible: page.mode === "image"; key: "bgFill"; title: "Fit"; choices: [["cover", "Fill"], ["fit", "Fit"], ["stretch", "Stretch"], ["tile", "Tile"], ["center", "Actual size"]]
                   text: ({ cover: "Covers the window. The edges may be cut off.", fit: "The whole picture, with space around it.", stretch: "Covers the window exactly. The picture may look squashed.", tile: "Repeats the picture.", center: "As big as it is." })[Theme.t.bgFill] }
        LookSegs { visible: page.mode === "image" && Theme.t.bgFill !== "stretch"; key: "bgAlign"; title: "Position"; choices: [["center", "Centre"], ["top", "Top"], ["bottom", "Bottom"], ["left", "Left"], ["right", "Right"]] }
        LookSlide { visible: page.mode === "image"; key: "bgOpacity"; title: "Opacity"; unit: " %"; text: "Lower lets the theme's colours show through." }
        LookSlide { visible: page.mode === "image"; key: "bgBlur"; title: "Blur"; unit: " px"; text: "Softens the picture. It is blurred once, not on every frame." }
        LookSlide { visible: page.mode === "image"; key: "bgScrim"; title: "Readability layer"; unit: " %"; last: true; text: "A veil of the window colour over the picture, so text stays easy to read." }
    }
}
