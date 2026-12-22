// SPDX-License-Identifier: GPL-3.0-or-later
// A look setting with a number. The window follows every move; letting go,
// or a pause, makes it one undo step.
import QtQuick
import CandyRoute 1.0
import ".."

Opt {
    id: o
    property string key
    property string unit: ""
    property int step: 1
    property var format: (v) => Math.round(v) + unit
    readonly property var spec: Look.spec(key)
    Slide { name: o.title; from: o.spec.min; to: o.spec.max; step: o.step; usual: o.spec.def; value: Theme.t[o.key]; format: o.format; onMoved: (v) => Look.set(o.key, v); onReleased: Look.settle() }
}
