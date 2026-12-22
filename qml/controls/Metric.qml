// SPDX-License-Identifier: GPL-3.0-or-later
// One measured number. Shows a dash until something was measured.
import QtQuick
import ".."

Column {
    property string label
    property string value: "–"
    property string note: ""
    property color tone: Theme.t.heading
    spacing: 0
    T { kind: "dim"; text: parent.label }
    T { kind: "value"; text: parent.value; color: parent.tone }
    T { visible: text.length > 0; kind: "tiny"; text: parent.note }
}
