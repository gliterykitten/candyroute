// SPDX-License-Identifier: GPL-3.0-or-later
// The look, as the pages use it. Every value comes from a token of Look
// (src/app/look.cpp), so a change in Customize is on screen at once.
pragma Singleton
import QtQuick
import CandyRoute 1.0

QtObject {
    readonly property QtObject t: Look.tokens

    // text: a font, size and weight each for body, headings, buttons and labels
    readonly property string font: t.bodyFamily
    readonly property int fs: t.bodySize
    readonly property int fsSmall: t.labelSize
    readonly property int fsTiny: Math.max(9, t.labelSize - 1)
    readonly property int medium: Math.min(900, t.bodyWeight + 100)      // titles of settings, the selected item
    function head(n) { return Math.round((fs + n) * t.headingScale / 100) }

    // space and size
    readonly property real space: t.density === "compact" ? 0.78 : t.density === "comfortable" ? 1.25 : 1
    function sp(n) { return Math.round(n * space) }
    readonly property int gap: sp(12)
    readonly property int pad: sp(14)
    readonly property real scale: t.controlSize === "small" ? 0.86 : t.controlSize === "large" ? 1.15 : 1
    readonly property int ctl: Math.round((Math.max(t.buttonSize, t.labelSize) + 18) * scale)      // height of a control
    readonly property int bar: t.sliderSize === "slim" ? 10 : t.sliderSize === "bold" ? 20 : 14    // thickness of a slider

    // shape
    readonly property int radius: t.radius
    function r(n) { return Math.round(n * t.radius / 12) }     // a corner drawn as n px in the default look
    readonly property int line: Math.max(1, t.border)          // edges that are always there: buttons, fields
    readonly property real cardAlpha: t.panelOpacity / 100
    readonly property real windowAlpha: t.windowOpacity / 100
    readonly property real faded: t.disabledOpacity / 100

    // motion: one-shot transitions only; nothing moves while idle
    readonly property real tempo: t.motion === "off" ? 0 : (t.motion === "reduced" ? 0.5 : 1) * 100 / t.speed
    readonly property int quick: Math.round(120 * tempo)
    readonly property int normal: Math.round(220 * tempo)
    readonly property bool lively: t.motion === "full"

    // how far a frame's ornament reaches into a card
    readonly property bool plain: t.frame === "none" || t.frame === "line"
    readonly property int frameWidth: t.frame === "line" ? t.border : t.frameWidth
    readonly property var frameReach: ({ none: 0, line: 0, double: 4, stitched: 6, pearls: 6, lace: 9, ribbon: 3, glow: 4 })
    readonly property int framePad: frameReach[t.frame] + Math.max(0, t.frame === "none" ? 0 : frameWidth - 1)

    // charts: the normal connection, the route in use, lost packets
    readonly property color direct: alpha(t.textDim, 0.6)
    readonly property color best: t.meterHigh
    readonly property color lost: t.meterClip
    function alpha(c, a) { return Qt.rgba(c.r, c.g, c.b, c.a * a) }
    function icon(name, color) { return "image://icon/" + name + "/" + (color || t.icon).toString().slice(-6) }

    // numbers; a dash where nothing was measured
    function has(v) { return v !== undefined && v !== null }
    function ms(v) { return has(v) ? (v < 10 ? v.toFixed(1) : Math.round(v)) + " ms" : "–" }
    function pct(v) { return has(v) ? (v > 0 && v < 10 ? v.toFixed(1) : Math.round(v)) + " %" : "–" }
    function score(v) { return has(v) ? String(v) : "–" }
    function time(s) { return s < 60 ? s + " s" : s < 3600 ? Math.floor(s / 60) + " min" : Math.floor(s / 3600) + " h " + Math.floor(s % 3600 / 60) + " min" }
}
