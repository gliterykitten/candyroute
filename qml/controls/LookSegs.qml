// SPDX-License-Identifier: GPL-3.0-or-later
// A look setting with a few choices: [[value, label], ...].
import QtQuick
import CandyRoute 1.0
import ".."

Opt {
    id: o
    property string key
    property var choices: []
    Segs { maxWidth: o.width; model: o.choices.map(c => ({ id: c[0], text: c[1] })); current: Theme.t[o.key]; onPicked: (id) => Look.put(o.key, id) }
}
