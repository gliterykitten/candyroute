// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import CandyRoute 1.0
import ".."
import "../controls"

Page {
    id: page
    property bool sure: false
    readonly property var p: Store.prefs
    readonly property var used: { for (const r of Optimizer.routes) if (r.used) return r; return null }
    component P: T { width: parent.width; wrapMode: Text.WordWrap; color: Theme.t.textSoft }
    component Fact: Item {
        property string k
        property string v
        width: parent.width; height: Math.max(a.implicitHeight, b.implicitHeight) + 14
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.t.lineSoft }
        T { id: a; y: 6; kind: "strong"; width: parent.width * 0.34; wrapMode: Text.WordWrap; text: parent.k }
        T { id: b; y: 6; x: parent.width * 0.34 + 14; width: parent.width - x; wrapMode: Text.WordWrap; color: Theme.t.textSoft; text: parent.v }
    }
    Card {
        width: parent.width; title: "Right now"; icon: "shield"; main: true
        P {
            text: Optimizer.matchOn.length ? "Your open match goes over " + Optimizer.matchOn + ". The next one goes over " + page.used.name + ". Every other program uses your normal connection."
                : !page.used || page.used.kind === "direct" ? "Nothing takes a detour. Every program uses your normal connection."
                : page.used.kind === "line" ? "Your game uses " + page.used.name + ". No server is in between."
                : "Your game's packets go through " + page.used.name + " (" + page.used.detail + "). Every other program uses your normal connection."
        }
        Fact { k: "Goes through a server"; v: "Only the game you optimize, only while CandyRoute says it is active: its IPv4 connections over UDP and TCP." }
        Fact { k: "Never does"; v: "Your browser, voice chat, downloads and everything else. Games over IPv6 and devices in your home network also keep the normal way." }
        Fact { k: "What a server can see"; v: "Your internet address, the game server's address, and when and how much you play. CandyRoute's servers keep that in memory for the connection only, forget a device within two minutes of silence and write none of it down." }
        Fact { k: "What the game sees"; v: "The server's address in place of yours." }
        P { kind: "dim"; text: "This is a gaming route, not a tool for hiding. It doesn't make you anonymous, and no system is completely secure. For relays you add, whoever runs them decides what is kept." }
    }
    Card {
        width: parent.width; title: "Your choices"; icon: "tune"
        Opt { title: "Keep a history of sessions"; text: "Game, times and measurements, on this computer only. Off: new sessions aren't written down."; Toggle { name: "Keep a history of sessions"; checked: page.p.history; onToggled: (v) => Store.setPref("history", v) } }
        Opt { title: "Look for servers when CandyRoute opens"; text: "Off: only when you open Servers and check, or when you optimize."; Toggle { name: "Look for servers when CandyRoute opens"; checked: page.p.serverCheck === "start"; onToggled: (v) => Store.setPref("serverCheck", v ? "start" : "manual") } }
        Opt {
            title: "Your game's name lookups"; last: true
            text: page.p.gameDns === "route" ? "Lookups the game sends itself go through the tunnel to Quad9, a non-profit. Lookups it leaves to a system service still go to your normal DNS." : "They go to your normal DNS, so it sees the names of game servers, as without CandyRoute."
            Segs { model: [{ id: "system", text: "Normal DNS" }, { id: "route", text: "Through the route" }]; current: page.p.gameDns; onPicked: (id) => Store.setPref("gameDns", id) }
        }
    }
    Card {
        width: parent.width; title: "Contacted since CandyRoute opened"; icon: "globe"
        subtitle: "Every computer that CandyRoute itself talked to, and why. CandyRoute sends no statistics or reports to anyone."
        P { visible: !Store.contacts.length; kind: "dim"; text: "None yet." }
        Repeater { model: Store.contacts; Fact { required property var modelData; k: modelData.host; v: modelData.why + (modelData.times > 1 ? ", " + modelData.times + " times" : "") } }
    }
    Card {
        width: parent.width; title: "Delete"; icon: "trash"
        Opt { title: "History, log and saved server list"; text: "Your settings, games, relays and look stay."; Btn { text: page.sure ? "Really delete" : "Delete"; icon: "trash"; onClicked: { if (page.sure) { Store.clearSessions(); Store.clearLog(); Servers.forget(); Store.say("Deleted.") } page.sure = !page.sure } } }
        Opt { visible: Servers.state !== "none"; last: true; title: "New device key"; text: "Nothing links the new key to the old one. A pass for the old key stops working, so you need a new one."; Btn { text: "Make a new key"; icon: "refresh"; onClicked: { Servers.newDevice(); Store.say("This device has a new key.") } } }
    }
}
