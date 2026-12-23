// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Dialogs
import CandyRoute 1.0
import ".."
import "../controls"

Page {
    id: page
    property bool adding: false
    property string removing: ""
    readonly property bool idle: Optimizer.state === "idle"
    function added(e, name) { if (e.length) Store.say(e); else { Store.say((name || "The relay") + " was added."); adding = false } }
    FileDialog { id: open; title: "Choose a WireGuard file"; nameFilters: ["WireGuard (*.conf)", "All files (*)"]; onAccepted: page.added(Store.addRelayFile(selectedFile), "") }

    Card {
        width: parent.width; title: "Side by side"; icon: "route"; main: true
        subtitle: Optimizer.routes.length ? (Optimizer.target.text ? "Measured to " + (Optimizer.target.kind === "custom" ? "" : "the ") + Optimizer.target.text : "") : "Compare measures every route without changing anything."
        extra: Btn { text: page.idle ? "Compare now" : "Stop"; icon: page.idle ? "chart" : "stop"; primary: page.idle; enabled: Optimizer.state !== "stopping"; onClicked: page.idle ? Optimizer.compare() : Optimizer.stop() }
        T { visible: text.length > 0; width: parent.width; wrapMode: Text.WordWrap; text: Optimizer.status; color: Theme.t.textSoft }
        Rectangle { visible: Optimizer.state === "measuring"; width: parent.width; height: 6; radius: 3; color: Theme.t.trackBg; Rectangle { width: parent.width * Optimizer.progress; height: 6; radius: 3; color: Theme.t.hot } }
        T { visible: Optimizer.problem.length > 0; width: parent.width; wrapMode: Text.WordWrap; text: Optimizer.problem; color: Theme.t.rose }
        Repeater { model: Optimizer.routes; RouteRow { width: parent.width; route: modelData } }
    }
    Card {
        width: parent.width; title: "Relays"; icon: "server"
        subtitle: "A relay is a server your game's traffic can pass through. It helps when your provider takes a poor path to the game server."
        extra: Btn { text: "Add a relay"; icon: "plus"; active: page.adding; onClicked: page.adding = !page.adding }
        Column {
            visible: page.adding; width: parent.width; spacing: 10
            T { width: parent.width; wrapMode: Text.WordWrap; color: Theme.t.textSoft
                text: "Any WireGuard file works: from a VPN service you use, or from a server of your own near the game server. For your own Debian, Ubuntu, Fedora or Arch server, run the CandyRoute relay script there. It prints the text to paste here." }
            Flow { width: parent.width; spacing: 8
                Btn { text: "Open a .conf file"; icon: "file"; onClicked: open.open() }
                Btn { text: "Copy the relay script"; icon: "copy"; onClicked: { Store.copy(Store.readText("relay/setup-relay.sh")); Store.say("Copied. Save it as setup-relay.sh on your server and run it with sudo.") } } }
            Rectangle {
                width: parent.width; height: 130; radius: Theme.r(9); color: Theme.t.well; border.color: conf.activeFocus ? Theme.t.hot : Theme.t.line
                Flickable { id: fl; anchors.fill: parent; anchors.margins: 10; contentHeight: conf.implicitHeight; clip: true; boundsBehavior: Flickable.StopAtBounds
                    TextEdit { id: conf; width: fl.width; height: Math.max(implicitHeight, fl.height); color: Theme.t.text; font.family: "monospace"; font.pixelSize: Theme.fsTiny; wrapMode: TextEdit.WrapAnywhere; selectByMouse: true; textFormat: TextEdit.PlainText; selectionColor: Theme.t.pink; selectedTextColor: Theme.t.onAccent
                        Accessible.name: "WireGuard config"
                        T { visible: !conf.text.length; kind: "dim"; text: "Or paste it here, starting with [Interface]" } } }
            }
            Row { spacing: 8
                Field { id: name; hint: "Name, e.g. Frankfurt"; width: 220 }
                Btn { text: "Add"; icon: "check"; primary: true; enabled: conf.text.trim().length > 0; onClicked: { const e = Store.addRelay(name.text, conf.text); page.added(e, name.text); if (!e.length) { conf.text = ""; name.text = "" } } } }
        }
        T { visible: !Store.relays.length && !page.adding; width: parent.width; wrapMode: Text.WordWrap; kind: "dim"; text: "No relays yet. Without one, CandyRoute can measure your connection and compare cable with Wi-Fi, but it has no other way through the internet to offer." }
        Repeater {
            model: Store.relays
            Item {
                id: relay
                required property var modelData
                width: parent.width; height: Theme.ctl + 14
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.t.lineSoft }
                Image { id: ri; x: 4; anchors.verticalCenter: parent.verticalCenter; source: Theme.icon("server"); width: 16; height: 16; sourceSize: Qt.size(32, 32) }
                Field { id: rn; anchors.left: ri.right; anchors.leftMargin: 10; anchors.verticalCenter: parent.verticalCenter; width: Math.min(220, parent.width * 0.35); text: relay.modelData.name; onAccepted: if (text.trim().length) Store.editRelay(relay.modelData.id, { name: text }) }
                T { anchors.left: rn.right; anchors.leftMargin: 12; anchors.right: ra.left; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter; kind: "dim"; text: relay.modelData.endpoint; elide: Text.ElideRight }
                Row { id: ra; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; spacing: 10
                    Toggle { name: "Use " + relay.modelData.name; anchors.verticalCenter: parent.verticalCenter; checked: relay.modelData.enabled; onToggled: (v) => Store.editRelay(relay.modelData.id, { enabled: v }) }
                    Btn { readonly property bool sure: page.removing === relay.modelData.id; icon: "trash"; text: sure ? "Really remove" : ""; tip: "Remove"; onClicked: sure ? Store.removeRelay(relay.modelData.id) : page.removing = relay.modelData.id } }
            }
        }
        T { visible: !page.idle && Store.relays.length > 0; kind: "tiny"; text: "Changes here are used the next time you optimize or compare." }
    }
    Card {
        width: parent.width; title: "The way there"; icon: "globe"
        subtitle: "The routers between you and the server. Some never answer; that is normal."
        extra: Row { spacing: 8
            Pick { id: which; width: 170; visible: Optimizer.state === "active"; model: Optimizer.routes.filter(r => r.ready).map(r => ({ id: String(r.slot), text: r.name })); current: String(Optimizer.slot); property string choice: ""; onPicked: (id) => { choice = id; current = id } }
            Btn { text: Optimizer.tracing ? "Looking…" : "Discover"; icon: "search"; enabled: !Optimizer.tracing; onClicked: Optimizer.discover(Optimizer.state === "active" ? Number(which.current) : 0) } }
        T { visible: Optimizer.hops.target !== undefined; width: parent.width; elide: Text.ElideRight; kind: "dim"; text: (Optimizer.hops.route || "") + " to the " + (Optimizer.hops.target || "") + (Optimizer.hops.ip ? " (" + Optimizer.hops.ip + ")" : "") }
        T { visible: !!Optimizer.hops.error; width: parent.width; wrapMode: Text.WordWrap; color: Theme.t.rose; text: Optimizer.hops.error || "" }
        Column {
            width: parent.width
            Repeater {
                id: hopList
                model: Optimizer.hops.list || []
                Item {
                    id: hop
                    required property var modelData
                    required property int index
                    readonly property real longest: { let m = 1; for (const h of Optimizer.hops.list) if (h.ping) m = Math.max(m, h.ping); return m }
                    width: parent.width; height: 26
                    Rectangle { x: 10; width: 2; y: hop.index ? 0 : 13; height: (hop.index === hopList.count - 1 ? 13 : 26) - y; color: Theme.t.line }
                    Rectangle { x: 6; width: 10; height: 10; radius: 5; anchors.verticalCenter: parent.verticalCenter; color: hop.modelData.last ? Theme.t.hot : hop.modelData.ip.length ? Theme.t.pink : Theme.t.trackBg; border.color: Theme.t.panel; border.width: 1 }
                    T { x: 28; width: 24; anchors.verticalCenter: parent.verticalCenter; kind: "tiny"; text: hop.modelData.ttl }
                    T { x: 54; width: 150; anchors.verticalCenter: parent.verticalCenter; font.pixelSize: Theme.fsSmall; elide: Text.ElideRight; text: hop.modelData.ip.length ? hop.modelData.ip : "no answer"; color: hop.modelData.ip.length ? Theme.t.text : Theme.t.textDim }
                    Rectangle { x: 212; height: 8; radius: 4; anchors.verticalCenter: parent.verticalCenter; visible: Theme.has(hop.modelData.ping); width: Math.max(8, (parent.width - 290) * (hop.modelData.ping || 0) / hop.longest); color: hop.modelData.last ? Theme.t.hot : Theme.t.pink }
                    T { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; font.pixelSize: Theme.fsSmall; text: Theme.ms(hop.modelData.ping) }
                }
            }
        }
    }
}
