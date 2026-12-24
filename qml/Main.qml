// SPDX-License-Identifier: GPL-3.0-or-later
// CandyRoute's window: the sidebar, the page on show, and the bar for looks
// that are not applied yet. Only the visible page exists.
import QtQuick
import QtQuick.Window
import CandyRoute 1.0
import "."
import "controls"

Window {
    id: win
    title: "CandyRoute"
    width: 1240; height: 800
    minimumWidth: 860; minimumHeight: 580
    visible: !Background.startHidden
    color: "transparent"
    // Qt's own file window, used where the desktop doesn't bring one, in the same colours
    palette {
        window: Theme.t.panel; base: Theme.t.panel; alternateBase: Theme.t.panelHi; button: Theme.t.panelHi; light: Theme.t.panelHi; midlight: Theme.t.panelHi; mid: Theme.t.line; dark: Theme.t.panelHi
        windowText: Theme.t.text; text: Theme.t.text; buttonText: Theme.t.text; placeholderText: Theme.t.textFaint; highlight: Theme.t.hot; highlightedText: Theme.t.onAccent
    }

    readonly property var groups: [
        { title: "Play", items: [
            { id: "dashboard", text: "Dashboard", icon: "home", sub: "Your game and its connection" },
            { id: "games", text: "Games", icon: "games", sub: "Everything you can optimize" },
            { id: "profile", text: "Game profile", icon: "profile", sub: "Settings for one game" } ] },
        { title: "Network", items: [
            { id: "optimization", text: "Optimization", icon: "bolt", sub: "How CandyRoute decides" },
            { id: "servers", text: "Servers", icon: "server", sub: "Where CandyRoute can take your game" },
            { id: "routes", text: "Routes", icon: "route", sub: "Every way to the game server" },
            { id: "statistics", text: "Statistics", icon: "chart", sub: "Live numbers and past sessions" },
            { id: "diagnostics", text: "Diagnostics", icon: "pulse", sub: "Find where a problem is" },
            { id: "log", text: "Log", icon: "log", sub: "What CandyRoute did, and why" } ] },
        { title: "Customize", items: [
            { id: "typography", text: "Typography", icon: "type", sub: "Fonts for text, headings, buttons and labels" },
            { id: "colors", text: "Colors", icon: "drop", sub: "Every colour, with a live preview" },
            { id: "themes", text: "Themes", icon: "heart", sub: "Ready-made looks and your own" },
            { id: "backgrounds", text: "Backgrounds", icon: "image", sub: "Colours, patterns or a picture of yours" },
            { id: "frames", text: "Frames", icon: "frame", sub: "The frame around every card" },
            { id: "appearance", text: "UI Appearance", icon: "tune", sub: "Corners, borders, spacing and controls" },
            { id: "layout", text: "Layout", icon: "layout", sub: "Dashboard, sidebar and page widths" },
            { id: "effects", text: "Effects", icon: "sparkle", sub: "Transparency, decorations and motion" },
            { id: "presets", text: "Presets", icon: "candy", sub: "Ready-made shape, spacing and type" },
            { id: "sliders", text: "Sliders", icon: "sliders", sub: "How sliders look and feel" } ] },
        { title: "CandyRoute", items: [
            { id: "privacy", text: "Privacy", icon: "shield", sub: "What goes where, and what is kept" },
            { id: "settings", text: "Settings", icon: "gear", sub: "Startup and behaviour" },
            { id: "about", text: "About", icon: "info", sub: "What CandyRoute can and can't do" } ] } ]
    function item(id) { for (const g of groups) for (const i of g.items) if (i.id === id) return i; return null }
    property string page: "dashboard"
    property string gameFilter: ""
    property string profileOf: ""        // whose profile is shown; empty: the selected game
    readonly property bool customizing: groups[2].items.some(i => i.id === page)
    readonly property bool slim: Theme.t.sidebar === "icons" || width < 980
    readonly property var folded: Store.prefs.folded.split(",")
    function fold(title) { Store.setPref("folded", folded.indexOf(title) >= 0 ? folded.filter(t => t !== title).join(",") : folded.concat(title).filter(t => t.length).join(",")) }
    function go(id) { if (item(id)) { page = id; if (id !== "profile") profileOf = ""; Store.setPref("page", id); if (id !== "games") { gameFilter = ""; find.text = "" } } }

    Component.onCompleted: {
        const g = String(Store.prefs.window).split(",").map(Number)
        if (g.length === 3 && g[0] >= minimumWidth && g[1] >= minimumHeight) { width = Math.min(g[0], Screen.desktopAvailableWidth || g[0]); height = Math.min(g[1], Screen.desktopAvailableHeight || g[1]); if (g[2]) visibility = Window.Maximized }
        if (item(Store.prefs.page)) page = Store.prefs.page
        remember.ready = true
    }
    Timer { id: remember; property bool ready: false; interval: 500
            onTriggered: { const max = win.visibility === Window.Maximized; const old = String(Store.prefs.window).split(",")
                           if (win.visibility === Window.Windowed || max) Store.setPref("window", (max && old.length === 3 ? old[0] + "," + old[1] : win.width + "," + win.height) + "," + (max ? 1 : 0)) } }
    onWidthChanged: if (remember.ready) remember.restart()
    onHeightChanged: if (remember.ready) remember.restart()
    onVisibilityChanged: (now) => {
        if (remember.ready) remember.restart()
        if (now === Window.Maximized) wasMax = true; else if (now === Window.Windowed) wasMax = false
        if (now === Window.Minimized && Background.seesMinimize && Store.prefs.minimizeToTray && Background.tray) { hide(); Background.sentAway() }
    }
    onClosing: (e) => {
        e.accepted = false
        if (Store.prefs.closeToTray && Background.tray) tuck()
        else leave()
    }
    property bool wasMax: false
    property point wasAt
    function tuck() { wasMax = visibility === Window.Maximized; wasAt = Qt.point(x, y); hide(); Background.sentAway() }
    function leave() { if (Optimizer.state === "active") ask.visible = true; else Background.leave() }
    function show_() {
        if (!visible || visibility === Window.Minimized) {
            const put = !visible && Background.seesMinimize && !wasMax && (wasAt.x || wasAt.y)
            if (wasMax) showMaximized(); else showNormal()
            if (put) { x = wasAt.x; y = wasAt.y }
        }
        raise(); requestActivate()
    }
    Connections { target: Background; function onReveal() { win.show_() } function onPageWanted(id) { win.go(id) } }

    Shortcut { sequence: "Ctrl+F"; onActivated: { win.go("games"); find.input.forceActiveFocus() } }
    Shortcut { sequences: [StandardKey.Quit]; onActivated: win.leave() }
    Shortcut { sequences: [StandardKey.Undo]; enabled: win.customizing && !(win.activeFocusItem instanceof TextInput); onActivated: Look.undo() }
    Shortcut { sequences: [StandardKey.Redo]; enabled: win.customizing && !(win.activeFocusItem instanceof TextInput); onActivated: Look.redo() }

    Backdrop { objectName: "probe"; readonly property int ms: Theme.normal; anchors.fill: parent }

    // ---------------------------------------------------------------- sidebar
    Rectangle {
        id: side
        width: win.slim ? 58 : Theme.t.sidebarWidth
        height: parent.height
        color: Theme.alpha(Theme.t.panel, 0.72 * Math.max(0.6, Theme.cardAlpha))
        Behavior on width { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }
        Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.t.lineSoft }
        Row {
            id: brand
            x: win.slim ? (side.width - 32) / 2 : 14; y: 14
            spacing: 9
            Image { source: "qrc:/assets/icons/candyroute.svg"; width: 32; height: 32; sourceSize: Qt.size(96, 96) }
            Column {
                visible: !win.slim
                anchors.verticalCenter: parent.verticalCenter
                T { text: "CandyRoute"; kind: "title"; width: side.width - 64; elide: Text.ElideRight; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 12 }
                T { text: "Gaming network"; kind: "tiny"; color: Theme.t.roseText; width: side.width - 64; elide: Text.ElideRight }
            }
        }
        Flickable {
            id: nav
            anchors.top: brand.bottom; anchors.topMargin: 12; anchors.bottom: parent.bottom; anchors.bottomMargin: 8
            width: side.width - 1
            contentHeight: tree.implicitHeight
            Rectangle { parent: nav; visible: nav.contentHeight > nav.height + 1; anchors.right: parent.right; anchors.rightMargin: 2; width: 3; radius: 1.5; color: Theme.alpha(Theme.t.hot, 0.45)
                        y: nav.visibleArea.yPosition * nav.height; height: nav.visibleArea.heightRatio * nav.height }
            clip: true; boundsBehavior: Flickable.StopAtBounds
            Column {
                id: tree
                x: 9; width: nav.width - 18
                Repeater {
                    model: win.groups
                    Column {
                        id: group
                        required property var modelData
                        required property int index
                        // the group of the page on show always stays open
                        readonly property bool open: win.slim || win.folded.indexOf(modelData.title) < 0 || modelData.items.some(i => i.id === win.page)
                        width: tree.width
                        spacing: 2
                        Item { width: 1; height: group.index ? 7 : 0 }
                        Rectangle { visible: group.index > 0; width: parent.width - 12; x: 6; height: 1; color: Theme.t.lineSoft }
                        Item {
                            visible: !win.slim; width: parent.width; height: gt.implicitHeight + 8
                            T { id: gt; x: 8; y: 5; text: group.modelData.title; kind: "tiny"; font.weight: Font.DemiBold; width: parent.width - 34; elide: Text.ElideRight }
                            Image { anchors.right: parent.right; anchors.rightMargin: 9; y: 5 + (gt.height - height) / 2; width: 10; height: 10; sourceSize: Qt.size(20, 20); source: Theme.icon("chevron", Theme.t.textFaint); rotation: group.open ? 0 : -90 }
                            Press { radius: Theme.r(7); name: (group.open ? "Fold " : "Unfold ") + group.modelData.title; onAct: win.fold(group.modelData.title) }
                        }
                        Item { visible: win.slim; width: 1; height: 3 }
                        Repeater {
                            model: group.open ? group.modelData.items : []
                            Rectangle {
                                id: leaf
                                required property var modelData
                                readonly property bool on: win.page === modelData.id
                                width: tree.width; height: Math.max(Math.round(28 * Theme.scale), Theme.fsSmall + 13)
                                radius: Theme.r(9)
                                color: on ? Theme.alpha(Theme.t.pink, Look.dark ? 0.28 : 0.62) : lm.containsMouse ? Theme.alpha(Theme.t.raised, 0.9) : Theme.alpha(Theme.t.raised, 0)
                                Behavior on color { ColorAnimation { duration: Theme.quick } }
                                Rectangle { visible: leaf.on; width: 3; height: 14; radius: 1.5; anchors.verticalCenter: parent.verticalCenter; color: Theme.t.hot }
                                Image { id: li; x: win.slim ? (parent.width - width) / 2 : 10; anchors.verticalCenter: parent.verticalCenter; source: Theme.icon(leaf.modelData.icon); width: 16; height: 16; sourceSize: Qt.size(32, 32) }
                                T { visible: !win.slim; anchors.left: li.right; anchors.leftMargin: 9; anchors.right: parent.right; anchors.rightMargin: 6; anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideRight
                                    text: leaf.modelData.text; font.pixelSize: Theme.fsSmall; font.weight: leaf.on ? Math.min(900, Theme.t.bodyWeight + 200) : Theme.t.bodyWeight; color: leaf.on ? (Look.dark ? Theme.t.plum : Theme.t.roseText) : Theme.t.textSoft }
                                Press { id: lm; radius: leaf.radius; name: leaf.modelData.text; onAct: win.go(leaf.modelData.id) }
                            }
                        }
                    }
                }
            }
        }
    }

    // ------------------------------------------------------------- header, page
    Item {
        id: main
        anchors.left: side.right; anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom
        Item {
            id: head
            x: 18; y: 12; width: parent.width - 36; height: Math.max(38, words.height)
            Column {
                id: words
                anchors.verticalCenter: parent.verticalCenter
                width: Math.max(0, tools.x - 14)
                T { text: win.item(win.page).text; kind: "page"; width: parent.width; elide: Text.ElideRight }
                T { text: win.item(win.page).sub; kind: "dim"; width: parent.width; elide: Text.ElideRight }
            }
            Row {
                id: tools
                anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                spacing: 8
                Rectangle {      // always shows whether anything is changed on this computer
                    readonly property bool on: Optimizer.state !== "idle"
                    visible: win.width > 960 || on
                    width: st.implicitWidth + 34; height: Theme.ctl; radius: height / 2
                    color: Theme.alpha(Theme.t.panel, 0.8); border.color: Theme.t.lineSoft
                    Rectangle { x: 12; width: 8; height: 8; radius: 4; anchors.verticalCenter: parent.verticalCenter; color: parent.on ? Theme.t.hot : Theme.t.trackBg }
                    T { id: st; x: 26; anchors.verticalCenter: parent.verticalCenter; font.pixelSize: Theme.fsSmall
                        text: Optimizer.phaseName }
                    Press { radius: parent.radius; name: st.text; onAct: win.go("dashboard") }
                }
                Field { id: find; objectName: "find"; width: 210; icon: "search"; hint: "Find a game"; onEdited: { const t = text; win.go("games"); win.gameFilter = t }
                        Binding { target: find; property: "text"; value: win.gameFilter; when: !find.input.activeFocus } }
                Btn { icon: Look.dark ? "sun" : "moon"; tip: Look.dark ? "Light mode" : "Dark mode"; onClicked: { const clean = !Look.dirty; Look.setDark(!Look.dark); if (clean) Look.apply() } }
            }
        }
        Loader {
            id: loader
            objectName: "page"
            anchors.top: head.bottom; anchors.topMargin: 10; anchors.bottom: bar.visible ? bar.top : parent.bottom; anchors.bottomMargin: 8
            readonly property int room: parent.width - 18
            width: Theme.t.contentMaxWidth < 20 ? room : Math.min(room, Math.max(600, Theme.t.contentMaxWidth))
            x: 12 + (room - width) / 2
            source: "pages/" + win.page.charAt(0).toUpperCase() + win.page.slice(1) + ".qml"
            onLoaded: if (Theme.normal > 0) appear.restart()
            ParallelAnimation {
                id: appear
                NumberAnimation { target: loader; property: "opacity"; from: 0.3; to: 1; duration: Theme.normal }
                NumberAnimation { target: shift; property: "y"; from: Theme.lively ? 8 : 0; to: 0; duration: Theme.normal; easing.type: Easing.OutCubic }
            }
            transform: Translate { id: shift }
        }
        Rectangle {      // the look's own bar: preview, undo, apply
            id: bar
            visible: win.customizing || Look.dirty
            anchors.bottom: parent.bottom; anchors.bottomMargin: 12
            x: 18; width: parent.width - 36; height: Theme.ctl + 16
            radius: Theme.radius
            color: Theme.t.panel; border.width: Theme.line; border.color: Look.dirty ? Theme.alpha(Theme.t.hot, 0.7) : Theme.t.lineSoft
            Shade {}
            Column {
                anchors.left: parent.left; anchors.leftMargin: 14; anchors.right: acts.left; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter
                T { kind: "strong"; text: Look.dirty ? "Preview, not applied yet" : "Your look is applied"; width: parent.width; elide: Text.ElideRight }
                T { kind: "tiny"; width: parent.width; elide: Text.ElideRight; text: Look.theme.length ? Look.currentName + (Look.edited ? ", edited" : "") : "Unsaved theme" }
            }
            Row {
                id: acts
                anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter
                spacing: 6
                Btn { icon: "undo"; tip: "Undo (Ctrl+Z)"; enabled: Look.canUndo; onClicked: Look.undo() }
                Btn { icon: "redo"; tip: "Redo (Ctrl+Shift+Z)"; enabled: Look.canRedo; onClicked: Look.redo() }
                Btn { text: "Defaults"; tip: "Candy Pink, as CandyRoute comes"; onClicked: Look.restoreDefaults() }
                Btn { text: "Reset"; tip: "Back to the look you applied"; enabled: Look.dirty; onClicked: Look.reset() }
                Btn { text: "Apply"; icon: "check"; primary: true; enabled: Look.dirty; onClicked: if (!Look.apply()) Store.say("Your look couldn't be saved.") }
            }
        }
    }
    Connections { target: loader.item; ignoreUnknownSignals: true; function onGo(id) { win.go(id) } function onLeave() { win.leave() } }

    FrameItem {
        visible: Theme.t.windowFrame && Theme.t.frame !== "none"
        anchors.fill: parent; anchors.margins: 2
        kind: Theme.t.frame; color: Theme.t.frameColor; fill: Theme.t.panel; thickness: Theme.frameWidth + 0.5; radius: Theme.radius
    }

    // ------------------------------------------------------------- messages
    Rectangle {
        id: toast
        property alias text: tt.text
        anchors.horizontalCenter: main.horizontalCenter
        y: parent.height - height - (bar.visible ? bar.height + 24 : 20)
        width: Math.min(tt.implicitWidth + 34, main.width - 60); height: tt.height + 20
        radius: Math.min(Theme.r(16), height / 2)
        color: Theme.t.plum
        opacity: 0; visible: opacity > 0; z: 950
        Behavior on opacity { NumberAnimation { duration: Theme.normal } }
        T { id: tt; anchors.centerIn: parent; width: Math.min(implicitWidth, main.width - 94); wrapMode: Text.WordWrap; color: Theme.t.panel }
        Timer { id: gone; interval: 5000; onTriggered: toast.opacity = 0 }
        MouseArea { anchors.fill: parent; onClicked: toast.opacity = 0 }
        Connections { target: Store; function onToast(text) { toast.text = text; toast.opacity = 1; gone.restart() } }
    }
    Rectangle {
        id: ask
        anchors.fill: parent; visible: false; z: 960
        color: Theme.alpha(Theme.t.shadow, 0.35)
        MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: (w) => w.accepted = true }
        Card {
            anchors.centerIn: parent; width: 400; main: true
            title: "Exit CandyRoute?"; icon: "bolt"
            T { width: parent.width; wrapMode: Text.WordWrap; text: "Optimizing stops, and your game goes back to the normal connection. In the middle of a match that can disconnect you." }
            Row {
                anchors.right: parent.right; spacing: 8
                Btn { text: "Keep playing"; primary: true; onClicked: ask.visible = false }
                Btn { text: "Exit"; onClicked: { ask.visible = false; Background.leave() } }
            }
        }
    }
}
