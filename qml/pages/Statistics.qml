// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Dialogs
import CandyRoute 1.0
import ".."
import "../controls"

Page {
    id: page
    readonly property var live: Optimizer.sideBySide
    property string only: ""
    property bool clearing: false
    readonly property var past: Store.sessions.filter(s => !only.length || s.gameId === only)
    FileDialog { id: save; title: "Save the report"; fileMode: FileDialog.SaveFile; acceptLabel: "Save"; defaultSuffix: "csv"; nameFilters: ["CSV table (*.csv)"]; onAccepted: Store.say(Store.exportSessions(selectedFile) || "The report was saved.") }

    component Bar: Item {
        id: bar
        property var v
        property real longest: 1
        property var format: Theme.ms
        property color c
        height: 16
        property bool strong: false
        readonly property bool fade: strong && Theme.t.meterStyle === "gradient"
        Rectangle { height: 10; radius: 5; anchors.verticalCenter: parent.verticalCenter; width: Theme.has(bar.v) ? Math.max(4, (bar.width - 70) * bar.v / bar.longest) : 0
                    gradient: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0; color: bar.fade ? Theme.t.meterLow : bar.c } GradientStop { position: 0.5; color: bar.fade ? Theme.t.meterMid : bar.c } GradientStop { position: 1; color: bar.c } } }
        T { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; kind: "tiny"; text: bar.format(bar.v) }
    }
    component Compare: Column {      // two bars per number, both measured during the same time
        id: cmp
        property var direct: ({})
        property var used: ({})
        property string usedName: ""
        spacing: 9
        Repeater {
            model: [["Ping", "ping", Theme.ms], ["Slowest 5 %", "p95", Theme.ms], ["Jitter", "jitter", Theme.ms], ["Packet loss", "loss", Theme.pct]]
            Item {
                id: line
                required property var modelData
                readonly property var a: cmp.direct[modelData[1]]
                readonly property var b: cmp.used[modelData[1]]
                readonly property real most: Math.max(a || 0, b || 0, 0.001)
                width: cmp.width; height: 36
                T { width: 92; anchors.verticalCenter: parent.verticalCenter; text: line.modelData[0]; font.pixelSize: Theme.fsSmall }
                Bar { x: 100; width: line.width - 100; y: 1; v: line.a; longest: line.most; format: line.modelData[2]; c: Theme.direct }
                Bar { x: 100; width: line.width - 100; y: 19; v: line.b; longest: line.most; format: line.modelData[2]; c: Theme.best; strong: true }
            }
        }
        Row { spacing: 16; Repeater { model: [["Direct", Theme.direct], [cmp.usedName, Theme.best]]
              Row { required property var modelData; spacing: 6; Rectangle { width: 12; height: 6; radius: 3; color: parent.modelData[1]; anchors.verticalCenter: parent.verticalCenter } T { kind: "tiny"; text: parent.modelData[0] } } } }
    }

    Card {
        width: parent.width; title: "This session"; icon: "chart"; main: true
        subtitle: Optimizer.state === "active" ? Theme.time(page.live.seconds || 0) + ", measured to the " + (Optimizer.target.text || "") + (page.live.switches ? ", " + page.live.switches + (page.live.switches === 1 ? " route change" : " route changes") : "") : "Numbers appear here while you optimize."
        T { visible: Optimizer.state === "active"; width: parent.width; wrapMode: Text.WordWrap; kind: "dim"; text: "Direct keeps being measured while you play, so both sides cover the same minutes. Nothing here is an estimate." }
        Compare { visible: Optimizer.state === "active" && page.live.direct !== undefined; width: parent.width; direct: page.live.direct || {}; used: page.live.used || {}; usedName: "Routes in use" }
    }
    Card {
        width: parent.width; title: "Every route, live"; icon: "pulse"; visible: Optimizer.state === "active"
        ChartItem {
            width: parent.width; height: 210; span: 180
            grid: Theme.t.lineSoft; label: Theme.t.textDim; lost: Theme.lost; family: Theme.t.labelFamily; fontSize: Theme.fsTiny
            readonly property var shades: [Theme.direct, Theme.best, Theme.t.lilac, Theme.t.pink, Theme.t.roseText]
            lines: Optimizer.routes.filter(r => r.ready).map(r => ({ color: shades[r.slot % 5], width: r.used ? 2.6 : 1.6, values: Optimizer.series(r.slot) }))
        }
        Flow { width: parent.width; spacing: 16; Repeater { model: Optimizer.routes.filter(r => r.ready)
               Row { required property var modelData; spacing: 6; Rectangle { width: 12; height: 4; radius: 2; anchors.verticalCenter: parent.verticalCenter; color: [Theme.direct, Theme.best, Theme.t.lilac, Theme.t.pink, Theme.t.roseText][modelData.slot % 5] } T { kind: "tiny"; text: modelData.name } } } }
    }
    Card {
        width: parent.width; title: "Past sessions"; icon: "log"; subtitle: "Kept on this computer only"
        extra: Row { spacing: 8; visible: Store.sessions.length > 0
            Pick { width: 180; model: { const seen = {}, out = [{ id: "", text: "All games" }]; for (const s of Store.sessions) if (!seen[s.gameId]) { seen[s.gameId] = 1; out.push({ id: s.gameId, text: s.game }) } return out } current: page.only; onPicked: (id) => page.only = id }
            Btn { icon: "save"; tip: "Save as a table (CSV)"; onClicked: { save.selectedFile = Store.saveAs("CandyRoute report.csv"); save.open() } }
            Btn { icon: "trash"; text: page.clearing ? "Really clear" : ""; tip: "Clear the history"; onClicked: { if (page.clearing) Store.clearSessions(); page.clearing = !page.clearing } } }
        T { visible: !page.past.length; width: parent.width; wrapMode: Text.WordWrap; kind: "dim"; text: "Sessions of 20 seconds or more are listed here, with direct and the used route side by side." }
        Repeater {
            model: page.past.slice(0, 40)
            Rectangle {
                id: s
                required property var modelData
                property bool open: false
                readonly property var d: modelData.direct
                readonly property var u: modelData.used
                readonly property var gain: Theme.has(d.ping) && Theme.has(u.ping) ? d.ping - u.ping : null
                width: parent.width; height: open ? 56 + more.height + 12 : 50; radius: Theme.r(10); clip: true
                color: Theme.alpha(Theme.t.well, 0.6); border.color: Theme.t.lineSoft
                Behavior on height { NumberAnimation { duration: Theme.quick } }
                Item {
                    width: parent.width; height: 50
                    Column { x: 12; width: parent.width - sums.width - 40; anchors.verticalCenter: parent.verticalCenter
                        T { kind: "strong"; text: s.modelData.game || "Game"; width: parent.width; elide: Text.ElideRight }
                        T { kind: "tiny"; width: parent.width; elide: Text.ElideRight; text: Qt.formatDateTime(new Date(s.modelData.start), "d MMM, HH:mm") + "  ·  " + Theme.time(s.modelData.seconds) + "  ·  " + s.modelData.route } }
                    Row { id: sums; anchors.right: parent.right; anchors.rightMargin: 14; anchors.verticalCenter: parent.verticalCenter; spacing: 12
                        T { anchors.verticalCenter: parent.verticalCenter; text: Theme.ms(s.d.ping) + "  →  " + Theme.ms(s.u.ping); font.pixelSize: Theme.fsSmall }
                        Tag { anchors.verticalCenter: parent.verticalCenter; tone: s.gain !== null && s.gain >= 1 ? "on" : "soft"; text: s.gain === null ? "–" : Math.abs(s.gain) < 1 ? "same ping" : (s.gain > 0 ? "−" : "+") + Theme.ms(Math.abs(s.gain)) } }
                    Press { radius: s.radius; name: s.modelData.game || "Session"; onAct: s.open = !s.open }
                }
                Loader { id: more; active: s.open; x: 14; y: 56; width: parent.width - 28
                    sourceComponent: Compare { direct: s.d; used: s.u; usedName: "Used: " + s.modelData.route } }
            }
        }
    }
}
