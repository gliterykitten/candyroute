// SPDX-License-Identifier: GPL-3.0-or-later
// The font of one kind of text: every installed one and your own, each in
// its own letters. All but body text can follow the body font.
import QtQuick
import CandyRoute 1.0
import ".."

Opt {
    id: o
    property string key
    title: "Font"
    readonly property string raw: Look.draft[key]
    readonly property bool follows: Look.spec(key).link.length > 0
    text: raw.length && Look.fonts.indexOf(raw) < 0 ? "“" + raw + "” isn't installed, so Rubik is used." : ""
    Pick {
        name: o.key
        model: [].concat(o.follows ? [{ id: "", text: "Same as body text" }] : [], [{ id: "Rubik", text: "Rubik, CandyRoute's font", font: "Rubik" }],
                         Look.fonts.filter(f => f !== "Rubik").map(f => ({ id: f, text: f, font: f })))
        current: o.raw
        onPicked: (id) => Look.put(o.key, id)
    }
}
