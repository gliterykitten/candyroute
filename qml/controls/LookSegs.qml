// SPDX-License-Identifier: GPL-3.0-or-later
// A look setting with a few choices: [[value, label], ...].
import QtQuick
import CandyRoute 1.0
import ".."

Opt {
    id: o
    property string key
    property var choices: []
    Segs { maxWidth: o.width; model: o.choices.map(c => ({ id: String(c[0]), text: c[1] })); current: String(Theme.t[o.key]); onPicked: (id) => Look.put(o.key, id) }
}
