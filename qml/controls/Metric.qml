// SPDX-License-Identifier: GPL-3.0-or-later
// One measured number. Shows a dash until something was measured.
import QtQuick
import ".."

Column {
    property string label
    property string value: "–"
    property string note: ""
    property var level: undefined      // 0 to 100, drawn as a bar
    property color tone: Theme.t.plum
    spacing: 0
    T { kind: "dim"; text: parent.label }
    T { kind: "value"; text: parent.value; color: parent.tone }
    T { visible: text.length > 0; kind: "tiny"; text: parent.note }
    Level { visible: Theme.has(parent.level); width: 84; height: 6; value: (parent.level || 0) / 100; bad: value < 0.5 }
}
