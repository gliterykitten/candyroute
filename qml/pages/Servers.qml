// SPDX-License-Identifier: GPL-3.0-or-later
// CandyRoute's servers: only those on the signed list, with what each of them
// answered just now.
import QtQuick
import CandyRoute 1.0
import ".."
import "../controls"

Page {
    id: page
    signal go(string id)
    readonly property var all: Servers.list
    readonly property string want: Store.prefs.servers
    readonly property bool none: Servers.state === "none"
    readonly property var used: { for (const r of Optimizer.routes) if (r.used) return r; return null }
    component P: T { width: parent.width; wrapMode: Text.WordWrap; color: Theme.t.textSoft }
    Component.onCompleted: Servers.watch(true)
    Component.onDestruction: Servers.watch(false)

    Card {
        width: parent.width; title: "Servers"; icon: "server"; main: true
        subtitle: page.none ? "" : "Measured from this computer, right now."
        extra: Btn { visible: !page.none; text: Servers.state === "loading" ? "Looking…" : "Check again"; icon: "refresh"; enabled: Servers.state !== "loading"; onClicked: Servers.refresh() }
        Column {
            visible: page.none || (Servers.state === "ready" && !page.all.length && !Servers.hidden && !Servers.checking); width: parent.width; spacing: 10
            T { kind: "strong"; text: "CandyRoute has no servers yet" }
            P { text: "Only servers that exist and passed their security and location tests are shown here, so for now there are none. The first ones are planned for Germany, the Netherlands, France, the United Kingdom and Poland." }
            P { text: "Until then you can use a relay: a small server of your own, or a WireGuard file from a VPN service." }
            Btn { text: "Relays"; icon: "route"; onClicked: page.go("routes") }
        }
        P { visible: (Servers.state === "loading" || Servers.checking) && !page.all.length; text: Servers.checking ? "Checking every server on the list…" : "Looking up the signed server list…" }
        P { visible: Servers.hidden > 0; kind: "dim"; text: Servers.hidden === 1 ? "One server on the list didn't answer or couldn't prove that it is the real one, so it isn't shown or used. The log says which." : Servers.hidden + " servers on the list didn't answer or couldn't prove that they are the real ones, so they aren't shown or used. The log says which." }
        P { visible: Servers.problem.length > 0; text: Servers.problem; color: Theme.t.rose }
        Opt {
            visible: page.all.length > 0; title: "Use"; last: true
            text: page.want === "off" ? "No server is used. Your relays still are." : page.want === "auto" ? "Up to five of the best are compared with your normal connection, through to the game server." : "Only your choice is compared with your normal connection."
            Pick {
                width: 240; name: "Which servers"; current: page.want; onPicked: (id) => Store.setPref("servers", id)
                model: [{ id: "auto", text: "The best ones, automatically" }].concat(Servers.countries.map(c => ({ id: "country:" + c.code, text: "Only " + c.name })), page.all.map(s => ({ id: "server:" + s.id, text: "Only " + s.city + " (" + s.id + ")" })), [{ id: "off", text: "None" }])
            }
        }
        Repeater {
            model: page.all
            Rectangle {
                id: row
                required property var modelData
                required property int index
                readonly property var s: modelData
                readonly property bool inUse: page.used !== null && page.used.server === s.id
                readonly property bool first: index === 0 || page.all[index - 1].country !== s.country
                width: parent.width; height: head.height + box.height; color: "transparent"
                Item { id: head; width: parent.width; height: row.first ? ht.implicitHeight + 10 : 0; T { id: ht; visible: row.first; y: 6; kind: "tiny"; font.weight: Font.DemiBold; text: row.s.name } }
                Rectangle {
                    id: box
                    anchors.top: head.bottom; width: parent.width; height: Math.max(names.height, nums.height) + 18; radius: Theme.r(10)
                    color: row.inUse ? Theme.t.baby : Theme.alpha(Theme.t.well, 0.6); border.color: row.inUse ? Theme.alpha(Theme.t.hot, 0.7) : Theme.t.lineSoft
                    opacity: row.s.allowed ? 1 : 0.6
                    Rectangle { id: dot; x: 13; width: 9; height: 9; radius: 5; anchors.verticalCenter: parent.verticalCenter; color: row.s.state === "online" ? Theme.t.hot : row.s.state === "offline" ? "transparent" : Theme.t.pink; border.width: 1.5; border.color: row.s.state === "offline" ? Theme.t.rose : "transparent" }
                    Column {
                        id: names
                        anchors.left: dot.right; anchors.leftMargin: 12; anchors.right: nums.left; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter; spacing: 2
                        T { kind: "strong"; width: parent.width; elide: Text.ElideRight; text: row.s.city + (row.inUse ? "  ·  in use" : Servers.best === row.s.id ? "  ·  recommended" : "") }
                        T { kind: "tiny"; width: parent.width; elide: Text.ElideRight; color: row.s.error ? Theme.t.rose : Theme.t.textDim; text: row.s.error || row.s.provider + ". Tested on " + row.s.checked + ", " + row.s.evidence }
                    }
                    Row {
                        id: nums
                        anchors.right: only.left; anchors.rightMargin: 14; anchors.verticalCenter: parent.verticalCenter; spacing: 20
                        component N: Column { property string k; property string v; T { kind: "tiny"; text: parent.k; anchors.right: parent.right } T { kind: "strong"; text: parent.v; anchors.right: parent.right } }
                        N { k: "Ping"; v: Theme.ms(row.s.ping) }
                        N { k: "Load"; v: row.s.state === "online" || row.s.state === "full" ? row.s.load + " %" : "–" }
                        N { k: "Status"; v: ({ checking: "Checking", online: "Available", full: "Full", offline: "Offline" })[row.s.state] }
                    }
                    Btn {
                        id: only
                        readonly property var here: { for (const r of Optimizer.routes) if (r.server === row.s.id && r.ready) return r; return null }
                        readonly property bool chosen: page.want === "server:" + row.s.id
                        anchors.right: parent.right; anchors.rightMargin: 9; anchors.verticalCenter: parent.verticalCenter
                        text: Optimizer.state === "active" && here ? "Use now" : chosen ? "Chosen" : "Choose"
                        active: chosen; enabled: !row.inUse
                        onClicked: Optimizer.state === "active" && here ? Optimizer.use(here.slot) : Store.setPref("servers", chosen ? "auto" : "server:" + row.s.id)
                    }
                }
            }
        }
        Opt {
            visible: page.all.length > 0 && page.want !== "off"; last: true; title: "Always use a server"
            text: "Also when your normal connection is just as good or better. It is still used if no server answers."
            Toggle { name: "Always use a server"; checked: Store.prefs.serverAlways; onToggled: (v) => Store.setPref("serverAlways", v) }
        }
    }
    Card {
        visible: Servers.needsPass && page.all.length > 0
        width: parent.width; title: "Your pass"; icon: "lock"
        subtitle: Servers.pass.good ? "Good until " + Servers.pass.until + ", for this device only." : Servers.pass.there ? "Your pass has expired. Ask for a new one." : "The servers let in devices with a pass. There is no account, name or password."
        P { text: "Send this device key to whoever runs the servers" + (Servers.contact.length ? " (" + Servers.contact + ")" : "") + ". It isn't a secret. The secret half never leaves this computer." }
        Flow { width: parent.width; spacing: 8
            Field { width: Math.min(430, parent.width); text: Servers.deviceKey; input.readOnly: true; input.selectByMouse: true; Accessible.name: "Device key" }
            Btn { text: "Copy key"; icon: "copy"; onClicked: { Store.copy(Servers.deviceKey); Store.say("Your device key was copied.") } } }
        Flow { width: parent.width; spacing: 8
            Field { id: paste; objectName: "pass"; most: 1100; hint: "Paste your pass, crp1.…"; width: Math.min(430, parent.width); onAccepted: use.clicked() }
            Btn { id: use; text: "Use pass"; icon: "check"; primary: paste.text.length > 0; enabled: paste.text.trim().length > 0; onClicked: { const e = Servers.setPass(paste.text); Store.say(e || "Your pass was saved."); if (!e.length) paste.text = "" } }
            Btn { visible: Servers.pass.there; text: "Remove pass"; icon: "trash"; onClicked: Servers.removePass() } }
    }
    Card {
        visible: !page.none
        width: parent.width; title: "How servers are checked"; icon: "shield"
        P { text: "The list is signed. CandyRoute refuses a list with a wrong signature, an expired one, or one older than it has already seen." + (Servers.validUntil.length ? " This one is good until " + Servers.validUntil + "." : "") }
        P { text: "Every server has a certificate of its own, named in that list. If another machine answers in its place, the connection ends before anything is sent." }
        P { text: "Your game's packets travel to the server inside a WireGuard tunnel. From the server to the game they are the same as without CandyRoute." }
        P { text: "A location is tested by timing the server's distance to known data centres. That can prove a claim wrong, but never completely right." }
    }
}
