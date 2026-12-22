// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import CandyRoute 1.0
import ".."
import "../controls"

Page {
    id: page
    Card {
        width: parent.width; title: "Connection check"; icon: "pulse"; main: true
        subtitle: "Tells a problem at home from one on the internet. Takes about six seconds."
        extra: Btn { text: Optimizer.diagnosing ? "Checking…" : "Check now"; icon: "pulse"; primary: true; enabled: !Optimizer.diagnosing; onClicked: Optimizer.diagnose() }
        T { visible: !Optimizer.findings.length; width: parent.width; wrapMode: Text.WordWrap; kind: "dim"; text: Optimizer.diagnosing ? "Measuring to your router and to the " + Library.regions.filter(r => r.id === Store.prefs.region).map(r => r.text)[0] + " data centre at the same time." : "Close downloads and streams first, or keep them running to see what they do to your ping." }
        Repeater {
            model: Optimizer.findings
            Item {
                id: f
                required property var modelData
                readonly property bool bad: modelData.level === "bad" || modelData.level === "warn"
                width: parent.width; height: w.height + 16
                Rectangle { width: 30; height: 30; radius: 15; y: 8; color: f.bad ? Theme.alpha(Theme.t.alert, 0.14) : Theme.t.blush
                    Image { anchors.centerIn: parent; width: 16; height: 16; sourceSize: Qt.size(32, 32); source: Theme.icon(f.bad ? "warn" : f.modelData.level === "good" ? "check" : "info", f.bad ? Theme.t.alert : Theme.t.accentText) } }
                Column { id: w; x: 42; y: 8; width: parent.width - 42
                    T { kind: "strong"; width: parent.width; wrapMode: Text.WordWrap; text: f.modelData.title }
                    T { kind: "dim"; width: parent.width; wrapMode: Text.WordWrap; text: f.modelData.text } }
            }
        }
    }
}
