// SPDX-License-Identifier: GPL-3.0-or-later
// Ready-made shape, spacing, type and motion. Colours, frame and background
// stay. Each one is a preview until Apply, and one step to undo.
import QtQuick
import CandyRoute 1.0
import ".."
import "../controls"

Studio {
    id: page
    readonly property var presets: [
        { name: "CandyRoute", text: "CandyRoute's own balance of space, shape and type.", v: { radius: 12, border: 1, shadowStrength: 100, density: "regular", controlSize: "regular", buttonStyle: "soft", sliderSize: "regular", bodySize: 13, labelSize: 12, buttonSize: 12, headingScale: 100, motion: "full", decorations: true, wash: true } },
        { name: "Compact", text: "Tighter spacing and smaller controls, so more fits on screen.", v: { density: "compact", controlSize: "small", bodySize: 12, labelSize: 11, buttonSize: 11, radius: 9, sliderSize: "slim" } },
        { name: "Roomy", text: "More space, bigger controls and easy-to-hit sliders.", v: { density: "comfortable", controlSize: "large", bodySize: 14, labelSize: 13, buttonSize: 13, sliderSize: "bold" } },
        { name: "Large text", text: "Bigger text everywhere, with the same layout.", v: { bodySize: 16, labelSize: 14, buttonSize: 14, headingScale: 110 } },
        { name: "Sharp", text: "Square corners, crisp borders and no shadows.", v: { radius: 0, border: 1, shadowStrength: 0, buttonStyle: "outline" } },
        { name: "Soft and round", text: "Rounder corners and deeper, softer shadows.", v: { radius: 20, border: 1, shadowStrength: 160, buttonStyle: "soft" } },
        { name: "Minimal", text: "No decorations, no glow, flat cards, quiet motion.", v: { decorations: false, wash: false, shadowStrength: 0, border: 1, motion: "reduced", buttonStyle: "outline" } },
        { name: "Still", text: "Turns animations off. Everything changes instantly.", v: { motion: "off" } } ]
    function matches(p, look) { for (const k in p.v) if (look[k] !== p.v[k]) return false; return true }
    Card {
        width: page.cardWidth; title: "Style presets"; icon: "heart"; main: true; subtitle: "Shape, spacing, type and motion. Your colours and background stay."
        Grid {
            id: g
            width: parent.width; columns: Math.max(1, Math.min(3, Math.floor((width + 10) / 240))); spacing: 10
            Repeater {
                model: page.presets
                Rectangle {
                    id: tile
                    required property var modelData
                    readonly property bool on: page.matches(modelData, Look.draft)
                    width: Math.floor((g.width - (g.columns - 1) * 10) / g.columns); height: Math.max(80, words.implicitHeight + 24)
                    radius: Theme.r(12); color: pm.containsMouse ? Theme.t.raised : Theme.alpha(Theme.t.panelHi, 0.7)
                    border.color: on ? Theme.t.hot : Theme.t.lineSoft; border.width: on ? 2 : Theme.line
                    Column { id: words; x: 12; y: 12; width: parent.width - 24; spacing: 2
                        T { kind: "strong"; width: parent.width; elide: Text.ElideRight; text: tile.modelData.name; color: tile.on ? Theme.t.roseText : Theme.t.text }
                        T { kind: "dim"; width: parent.width; wrapMode: Text.WordWrap; text: tile.modelData.text } }
                    Press { id: pm; radius: tile.radius; name: tile.modelData.name + " preset"; onAct: Look.putAll(tile.modelData.v) }
                }
            }
        }
    }
    Card {
        width: page.cardWidth; title: "Start over"; icon: "refresh"
        Opt { last: true; title: "CandyRoute's original look"; text: "Candy Pink with every setting as CandyRoute comes, colours and fonts included. A preview until you apply it."; Btn { text: "Restore defaults"; icon: "undo"; onClicked: Look.restoreDefaults() } }
    }
}
