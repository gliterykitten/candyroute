// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Window
import CandyRoute 1.0
import ".."
import "../controls"

Page {
    id: page
    signal go(string id)
    readonly property string gameId: (Window.window && Window.window.profileOf) || Store.prefs.game
    readonly property var game: { Library.games; return Library.game(gameId) }
    readonly property var p: { Library.games; return Library.profile(gameId) }
    readonly property bool has: game.name !== undefined
    function put(k, v) { Library.setProfile(gameId, k, v) }

    Card {
        visible: !page.has; width: parent.width; main: true
        title: "No game chosen"; icon: "games"; subtitle: "Pick a game, and its own settings appear here."
        Btn { text: "Choose a game"; primary: true; icon: "games"; onClicked: page.go("games") }
    }
    Card {
        visible: page.has; width: parent.width; main: true
        Item {
            width: parent.width; height: Math.max(92, words.height)
            GameTile { id: tile; width: 70; height: 92; game: page.game }
            Column {
                id: words
                x: 86; width: parent.width - 86 - acts.width - 12; anchors.verticalCenter: parent.verticalCenter; spacing: 3
                T { kind: "page"; text: page.game.name || ""; width: parent.width; elide: Text.ElideRight }
                T { kind: "dim"; width: parent.width; wrapMode: Text.WordWrap; text: page.game.note || "Settings here only affect this game." }
                T { visible: !!page.game.exe; kind: "tiny"; width: parent.width; elide: Text.ElideRight; text: "Recognised by: " + (page.game.exe || "") + (page.game.steam ? ", Steam " + page.game.steam : "") }
            }
            Row {
                id: acts
                anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; spacing: 8
                Btn { icon: page.game.favorite ? "heart-full" : "heart"; tip: "Favourite"; onClicked: page.put("favorite", !page.game.favorite) }
                Btn { visible: !!page.game.custom; icon: "trash"; tip: "Remove from CandyRoute"; onClicked: { Library.removeGame(page.gameId); page.go("games") } }
                Btn { text: Store.prefs.autoRoute ? "Use this game" : "Optimize"; icon: "bolt"; primary: true; enabled: Optimizer.state === "idle" || Store.prefs.autoRoute && page.gameId !== Optimizer.game
                      onClicked: { if (!Optimizer.select(page.gameId)) return; if (Optimizer.state === "idle") Optimizer.start(page.gameId); page.go("dashboard") } }
            }
        }
    }
    Card {
        visible: page.has; width: parent.width; title: "What to measure"; icon: "globe"
        subtitle: "Until the game is in a match, CandyRoute needs a place to measure to."
        Opt { title: "City to measure to"; text: "A large data centre in that city stands in for the game server."
              Pick { model: [{ id: "", text: "Default (" + Library.regions.filter(r => r.id === Store.prefs.region).map(r => r.text)[0] + ")" }].concat(Library.regions); current: page.p.region; onPicked: (id) => page.put("region", id) } }
        Opt { title: "Exact server address"; text: "If you know it, for example a community server. It is then used for everything."
              Field { text: page.p.server; hint: "Name or IP address"; onAccepted: page.put("server", text.trim()); input.onActiveFocusChanged: if (!input.activeFocus) page.put("server", text.trim()) } }
        Opt { last: true; enabled: page.p.server.length > 0; title: "How to measure that address"; text: "Automatic tries ping first and a TCP connection when ping gets no answer."
              Column { spacing: 6
                  Segs { model: [{ id: "auto", text: "Automatic" }, { id: "icmp", text: "Ping" }, { id: "tcp", text: "TCP" }]; current: page.p.method; onPicked: (id) => page.put("method", id) }
                  Field { visible: page.p.method !== "icmp"; width: 120; text: String(page.p.port); hint: "TCP port"; input.validator: IntValidator { bottom: 1; top: 65535 } onAccepted: if (input.acceptableInput) page.put("port", Number(text)); input.onActiveFocusChanged: if (!input.activeFocus && input.acceptableInput) page.put("port", Number(text)) } } }
    }
    Card {
        visible: page.has; width: parent.width; title: "Route"; icon: "route"
        Opt { title: "Relay region"; text: "Where CandyRoute's servers for this game should be. Your own relays always take part."
              Pick { model: [{ id: "", text: "Default (" + (Servers.areas.filter(a => a.id === Store.prefs.relayArea)[0] || { text: Store.prefs.relayArea }).text + ")" }].concat(Servers.areas); current: page.p.area; onPicked: (id) => page.put("area", id) } }
        Opt { title: "Which route"; text: "Direct keeps the normal connection and only watches it."
              Segs { model: [{ id: "auto", text: "Best measured" }, { id: "direct", text: "Always direct" }]; current: page.p.route; onPicked: (id) => page.put("route", id) } }
        Opt { last: true; title: "Switch while playing"; text: "Moves new connections to a route that stays clearly better. An open match keeps its route, unless that route fails."
              Toggle { name: "Switch while playing"; checked: page.p.autoSwitch; onToggled: (v) => page.put("autoSwitch", v) } }
    }
    Btn { visible: page.has; text: "Reset this profile"; icon: "undo"; onClicked: Library.resetProfile(page.gameId) }
}
