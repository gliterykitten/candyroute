// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import CandyRoute 1.0
import ".."

Opt {
    id: o
    property string key
    Toggle { name: o.title; checked: Theme.t[o.key]; onToggled: (v) => Look.put(o.key, v) }
}
