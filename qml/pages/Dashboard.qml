// SPDX-License-Identifier: GPL-3.0-or-later
// The selected game, its connection, and Optimize. Customize > Layout picks
// the arrangement and which cards are here.
import QtQuick
import QtQuick.Window
import CandyRoute 1.0
import ".."
import "../controls"

Page {
    id: page
    signal go(string id)
    readonly property string gameId: Store.prefs.game
    readonly property var game: { Library.games; return Library.game(gameId) }
    readonly property bool chosen: game.name !== undefined
    readonly property bool busy: Optimizer.state !== "idle"
    readonly property bool active: Optimizer.state === "active"
    readonly property bool auto: Store.prefs.autoRoute
    readonly property var used: { for (const r of Optimizer.routes) if (r.used) return r; for (const r of Optimizer.routes) if (r.slot === 0) return r; return {} }
    readonly property string mode: Theme.t.dashboard
    readonly property bool wide: columns(424) >= 2

    function profile() { if (Window.window && Window.window.profileOf !== undefined) Window.window.profileOf = ""; page.go("profile") }

    component Go: Rectangle {      // the big button
        id: go
        property int size: 132
        readonly property bool ready: page.chosen || page.busy
        readonly property string word: ({ idle: page.auto ? "Connect" : "Optimize", active: page.auto ? "Disconnect" : "Stop", stopping: "Restoring" })[Optimizer.state] || "Cancel"
        width: size; height: size; radius: size / 2
        color: Theme.t.baby; border.color: Theme.alpha(Theme.t.hot, 0.45); border.width: 1
        Rectangle {
            anchors.fill: parent; anchors.margins: 9; radius: width / 2
            opacity: go.ready ? 1 : 0.5
            gradient: Gradient { GradientStop { position: 0; color: Theme.t.pink } GradientStop { position: 1; color: Qt.tint(Theme.t.pink, Theme.alpha(Theme.t.hot, 0.6)) } }
            border.color: Theme.alpha(Theme.t.hot, 0.8)
            scale: gm.pressed && Theme.lively ? 0.96 : gm.containsMouse && Theme.lively ? 1.03 : 1
            Behavior on scale { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutBack } }
            Column {
                anchors.centerIn: parent; spacing: 4
                Image { anchors.horizontalCenter: parent.horizontalCenter; source: Theme.icon(page.active ? "stop" : "bolt", Theme.t.onAccent); width: go.size * 0.22; height: width; sourceSize: Qt.size(80, 80) }
                T { anchors.horizontalCenter: parent.horizontalCenter; kind: "button"; color: Theme.t.onAccent; font.pixelSize: Theme.t.buttonSize + 2
                    text: go.word }
            }
        }
        Canvas {      // how far the comparison is
            id: ring
            anchors.fill: parent
            visible: Optimizer.state === "measuring"
            property real p: Optimizer.progress
            onPChanged: requestPaint()
            onPaint: { const c = getContext("2d"); c.reset(); c.lineWidth = 5; c.lineCap = "round"; c.strokeStyle = Theme.t.hot.toString(); c.beginPath(); c.arc(width / 2, height / 2, width / 2 - 4, -Math.PI / 2, -Math.PI / 2 + Math.max(0.03, p) * 2 * Math.PI); c.stroke() }
        }
        Press { id: gm; enabled: go.ready && Optimizer.state !== "stopping"; radius: go.radius; name: go.word; onAct: page.busy ? Optimizer.stop() : Optimizer.start(page.gameId) }
    }
    component Numbers: Flow {
        spacing: Theme.sp(26)
        visible: Theme.t.dashNumbers
        Metric { label: "Ping"; value: Theme.ms(page.used.ping) }
        Metric { label: "Jitter"; value: Theme.ms(page.used.jitter) }
        Metric { label: "Packet loss"; value: Theme.pct(page.used.loss); tone: page.used.loss > 2 ? Theme.t.rose : Theme.t.plum }
        Metric { label: "Stability"; value: Theme.score(page.used.stability); level: page.used.stability }
    }
    component Words: Column {
        spacing: 3
        property bool centered: false
        T { width: parent.width; horizontalAlignment: parent.centered ? Text.AlignHCenter : Text.AlignLeft; kind: "hero"; text: page.chosen ? page.game.name : Optimizer.phaseName; elide: Text.ElideRight }
        T { width: parent.width; wrapMode: Text.WordWrap; kind: "strong"; color: Theme.t.roseText; horizontalAlignment: parent.centered ? Text.AlignHCenter : Text.AlignLeft; text: Optimizer.phaseName; visible: page.chosen }
        Row {      // how far it is: scan, choose, prepare, ready, game, optimized
            visible: Optimizer.step > 0; spacing: 5; topPadding: 3; bottomPadding: 4
            anchors.horizontalCenter: parent.centered ? parent.horizontalCenter : undefined
            Repeater { model: 6; Rectangle { required property int index; width: 26; height: 5; radius: 2.5; color: index < Optimizer.step ? Theme.t.hot : Theme.t.trackBg } }
        }
        T {
            width: parent.width; wrapMode: Text.WordWrap; horizontalAlignment: parent.centered ? Text.AlignHCenter : Text.AlignLeft; color: Theme.t.textSoft
            text: Optimizer.phase === "disconnected" && Optimizer.problem.length ? Optimizer.problem
                : Optimizer.phase === "disconnected" && Library.running.indexOf(page.gameId) >= 0 ? "The game is running. " + (page.auto ? "Connect" : "Optimize") + " before you join a match, because an open match keeps its route."
                : Optimizer.phaseText
        }
        T {        // the relay behind it, with what it measures now
            readonly property var r: Optimizer.relay
            visible: page.active && r.name !== undefined; width: parent.width; wrapMode: Text.WordWrap; horizontalAlignment: parent.centered ? Text.AlignHCenter : Text.AlignLeft
            kind: "dim"; text: visible ? "Relay: " + r.name + (r.detail ? ", " + r.detail : "") + (r.used && Theme.t.dashNumbers ? "" : "  ·  " + Theme.ms(r.ping) + "  ·  jitter " + Theme.ms(r.jitter) + "  ·  " + Theme.pct(r.loss) + " lost") + (r.load !== undefined && r.load !== null ? "  ·  load " + r.load + " %" : "") + "  ·  " + (r.verified ? "verified" : "not verified") : ""
        }
        T { visible: page.active && Optimizer.status.length > 0 && Optimizer.phase !== "none" && Optimizer.phase !== "reconnecting"; width: parent.width; wrapMode: Text.WordWrap; kind: "dim"; text: Optimizer.status; horizontalAlignment: parent.centered ? Text.AlignHCenter : Text.AlignLeft }
        T { visible: Optimizer.problem.length > 0 && page.busy && Optimizer.phase !== "reconnecting"; width: parent.width; wrapMode: Text.WordWrap; kind: "dim"; color: Theme.t.rose; text: Optimizer.problem; horizontalAlignment: parent.centered ? Text.AlignHCenter : Text.AlignLeft }
        T { visible: page.active && Optimizer.target.text !== undefined; width: parent.width; wrapMode: Text.WordWrap; kind: "tiny"; horizontalAlignment: parent.centered ? Text.AlignHCenter : Text.AlignLeft
            text: "Measured to: " + Optimizer.target.text + (Optimizer.target.kind === "region" ? ". It stands in until CandyRoute sees your game's own server." : "") }
    }
    component Region: Row {      // where the relay should be, for this game
        visible: page.chosen && page.auto; spacing: 10
        T { kind: "dim"; text: "Relay region"; anchors.verticalCenter: parent.verticalCenter }
        Segs { visible: Servers.areas.length <= 3; model: Servers.areas.map(a => ({ id: a.id, text: a.id === "auto" ? "Auto" : a.text })); current: Optimizer.area; onPicked: (id) => Optimizer.setArea(id) }
        Pick { visible: Servers.areas.length > 3; width: 200; name: "Relay region"; model: Servers.areas; current: Optimizer.area; onPicked: (id) => Optimizer.setArea(id) }
    }
    component Actions: Flow {
        spacing: 8
        Btn { visible: Optimizer.phase === "none"; text: "Add a relay"; icon: "plus"; primary: true; onClicked: page.go("routes") }
        Btn { visible: page.busy && page.auto && Optimizer.state === "active"; text: "Reconnect"; icon: "refresh"; onClicked: Optimizer.reconnect() }
        Btn { visible: page.chosen && !!page.game.steam && !Optimizer.gameSeen && Library.running.indexOf(page.gameId) < 0; text: "Play"; icon: "play"; onClicked: { const e = Library.launch(page.gameId); if (e.length) Store.say(e) } }
        Btn { visible: page.chosen; text: "Profile"; icon: "profile"; onClicked: page.profile() }
        Btn { text: page.chosen ? "Change game" : "Choose a game"; icon: "games"; primary: !page.chosen; onClicked: page.go("games") }
    }

    component Hero: Card {
        id: hero
        main: true
        Item {
            width: parent.width
            readonly property bool roomy: width > 620
            implicitHeight: roomy ? Math.max(left.height, 132) : left.height + 148
            GameTile { id: tile; visible: page.chosen && parent.width > 560; width: 84; height: 116; game: page.game }
            Column {
                id: left
                x: tile.visible ? 102 : 0
                width: parent.width - x - (parent.roomy ? 160 : 0) - (sweets.visible ? 196 : 0)
                spacing: Theme.sp(12)
                Words { width: parent.width }
                Numbers { width: parent.width }
                Region {}
                Actions { width: parent.width }
            }
            Image { id: sweets; visible: Theme.t.decorations && parent.width > 900; source: "qrc:/assets/deco/candies.svg"; width: 178; height: 82; sourceSize: Qt.size(380, 176); anchors.right: go1.left; anchors.rightMargin: 18; y: 0; opacity: 0.95 }
            Go { id: go1; x: parent.roomy ? parent.width - width - 6 : (parent.width - width) / 2; y: parent.roomy ? (parent.height - height) / 2 : left.height + 14 }
        }
    }
    component Live: Card {
        title: "Ping, live"; icon: "chart"
        subtitle: page.active ? "Direct and the route in use, measured at the same time" : "Drawn while CandyRoute is optimizing"
        ChartItem {
            width: parent.width; height: 170
            grid: Theme.t.lineSoft; label: Theme.t.textDim; lost: Theme.lost; family: Theme.t.labelFamily; fontSize: Theme.fsTiny
            lines: { Optimizer.routes; const slot = Optimizer.slot, out = [{ color: slot ? Theme.direct : Theme.best, width: 2, values: Optimizer.series(0) }]
                     if (slot) out.push({ color: Theme.best, width: 2.4, values: Optimizer.series(slot) }); return out }
        }
        Row {
            spacing: 16
            Repeater {
                model: Optimizer.slot ? [["Direct", Theme.direct], [page.used.name || "", Theme.best], ["Lost", Theme.lost]] : [["Direct", Theme.best], ["Lost", Theme.lost]]
                Row { required property var modelData; spacing: 6
                      Rectangle { width: 12; height: 4; radius: 2; color: parent.modelData[1]; anchors.verticalCenter: parent.verticalCenter }
                      T { kind: "tiny"; text: parent.modelData[0] } }
            }
        }
    }
    component Ways: Card {
        title: "Routes"; icon: "route"
        extra: Btn { text: "All routes"; onClicked: page.go("routes") }
        T { visible: !Optimizer.routes.length; width: parent.width; wrapMode: Text.WordWrap; kind: "dim"
            text: Servers.best.length && Store.prefs.servers !== "off" ? "CandyRoute's servers are ready to compare with your normal connection. The closest is " + Servers.list.filter(s => s.id === Servers.best)[0].city + "." : Store.relays.length ? (n => n === 1 ? "1 relay is ready to compare with your normal connection." : n ? n + " relays are ready to compare with your normal connection." : "Your relays are turned off. Turn one on in Routes.")(Store.relays.filter(r => r.enabled).length) : "Only your normal connection so far. Add a relay under Routes to give CandyRoute something to choose from." }
        Repeater {
            model: Optimizer.routes
            RouteRow { width: parent.width; route: modelData; compact: true }
        }
    }
    component Quick: Card {
        title: "Your games"; icon: "games"
        Flow {
            width: parent.width; spacing: 10
            Repeater {
                model: Library.games.slice(0, Math.max(3, Math.floor(parent.width / 86)))
                Item {
                    required property var modelData
                    width: 76; height: 104
                    GameTile { id: q; width: 76; height: 78; game: modelData }
                    Rectangle { anchors.fill: q; radius: q.radius; color: "transparent"; border.width: 2; border.color: modelData.id === page.gameId ? Theme.t.hot : qm.containsMouse ? Theme.t.pink : "transparent" }
                    T { anchors.top: q.bottom; anchors.topMargin: 5; width: parent.width; kind: "tiny"; text: modelData.name; elide: Text.ElideRight; horizontalAlignment: Text.AlignHCenter }
                    Press { id: qm; name: modelData.name; onAct: Optimizer.select(modelData.id) }
                }
            }
        }
    }

    // ---- the three arrangements
    Column {
        visible: page.mode === "spotlight"; width: parent.width; spacing: Theme.gap
        Loader { active: parent.visible; width: parent.width; sourceComponent: Hero {} }
        Grid {
            width: parent.width; spacing: Theme.gap
            columns: page.wide && Theme.t.dashChart && Theme.t.dashRoutes ? 2 : 1
            Loader { active: page.mode === "spotlight" && Theme.t.dashChart; visible: active; width: parent.columns === 2 ? Math.floor((page.innerWidth - Theme.gap) * 0.56) : page.innerWidth; sourceComponent: Live {} }
            Loader { active: page.mode === "spotlight" && Theme.t.dashRoutes; visible: active; width: parent.columns === 2 ? page.innerWidth - Theme.gap - Math.floor((page.innerWidth - Theme.gap) * 0.56) : page.innerWidth; sourceComponent: Ways {} }
        }
        Loader { active: page.mode === "spotlight" && Theme.t.dashGames; visible: active; width: parent.width; sourceComponent: Quick {} }
    }
    Grid {
        visible: page.mode === "columns"; width: parent.width; spacing: Theme.gap
        columns: page.wide ? 2 : 1
        readonly property int side: columns === 2 ? 330 : page.innerWidth
        Loader {
            active: page.mode === "columns"; width: parent.side
            sourceComponent: Card {
                main: true
                Column {
                    width: parent.width; spacing: Theme.sp(14)
                    Go { anchors.horizontalCenter: parent.horizontalCenter; size: 150 }
                    Words { width: parent.width; centered: true }
                    Grid { visible: Theme.t.dashNumbers; columns: 2; width: parent.width; rowSpacing: 10
                           Repeater { model: [["Ping", Theme.ms(page.used.ping)], ["Jitter", Theme.ms(page.used.jitter)], ["Packet loss", Theme.pct(page.used.loss)], ["Stability", Theme.score(page.used.stability), page.used.stability]]
                                      Metric { required property var modelData; width: parent.width / 2; label: modelData[0]; value: modelData[1]; level: modelData[2] } } }
                    Region {}
                    Flow { width: parent.width; spacing: 8
                           Btn { visible: page.auto && Optimizer.state === "active"; text: "Reconnect"; icon: "refresh"; onClicked: Optimizer.reconnect() }
                           Btn { visible: page.chosen; text: "Profile"; icon: "profile"; onClicked: page.profile() }
                           Btn { text: page.chosen ? "Change game" : "Choose a game"; icon: "games"; onClicked: page.go("games") } }
                }
            }
        }
        Column {
            width: parent.columns === 2 ? page.innerWidth - parent.side - Theme.gap : page.innerWidth; spacing: Theme.gap
            Loader { active: page.mode === "columns" && Theme.t.dashChart; visible: active; width: parent.width; sourceComponent: Live {} }
            Loader { active: page.mode === "columns" && Theme.t.dashRoutes; visible: active; width: parent.width; sourceComponent: Ways {} }
            Loader { active: page.mode === "columns" && Theme.t.dashGames; visible: active; width: parent.width; sourceComponent: Quick {} }
        }
    }
    Loader {
        active: page.mode === "focus"; visible: active; width: parent.width
        sourceComponent: Card {
            main: true
            Column {
                width: parent.width; spacing: Theme.sp(18); topPadding: 14; bottomPadding: 14
                Image { visible: Theme.t.decorations; anchors.horizontalCenter: parent.horizontalCenter; source: "qrc:/assets/deco/candies.svg"; width: 220; height: 101; sourceSize: Qt.size(440, 202) }
                Words { anchors.horizontalCenter: parent.horizontalCenter; width: Math.min(560, parent.width); centered: true }
                Go { anchors.horizontalCenter: parent.horizontalCenter; size: 176 }
                Row { visible: Theme.t.dashNumbers; anchors.horizontalCenter: parent.horizontalCenter; spacing: Theme.sp(30)
                      Metric { label: "Ping"; value: Theme.ms(page.used.ping) } Metric { label: "Jitter"; value: Theme.ms(page.used.jitter) }
                      Metric { label: "Packet loss"; value: Theme.pct(page.used.loss) } Metric { label: "Stability"; value: Theme.score(page.used.stability); level: page.used.stability } }
                Region { anchors.horizontalCenter: parent.horizontalCenter }
                Actions { anchors.horizontalCenter: parent.horizontalCenter }
            }
        }
    }
}
