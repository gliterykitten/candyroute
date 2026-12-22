// SPDX-License-Identifier: GPL-3.0-or-later
// A look setting with a number.
import QtQuick
import CandyRoute 1.0
import ".."

Opt {
    id: o
    property string key
    property string unit: ""
    readonly property var spec: Look.spec(key)
    Slide { name: o.title; from: o.spec.min; to: o.spec.max; value: Theme.t[o.key]; format: (v) => v + o.unit; onMoved: (v) => Look.set(o.key, v); onReleased: Look.settle() }
}
