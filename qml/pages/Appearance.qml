// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import CandyRoute 1.0
import ".."
import "../controls"

Studio {
    id: page
    Card {
        width: page.cardWidth; title: "Shape"; icon: "layout"; main: true; subtitle: "Corners, borders and shadows"
        LookSlide { key: "radius"; title: "Corner radius"; unit: " px"; text: "0 gives square corners." }
        LookSlide { key: "border"; title: "Border width"; unit: " px"; text: "Cards with a plain line, buttons and fields." }
        LookSlide { key: "shadowStrength"; title: "Shadows"; unit: " %"; last: true; text: "0 turns them off." }
    }
    Card {
        width: page.cardWidth; title: "Spacing and size"; icon: "tune"
        LookSegs { key: "density"; title: "Density"; text: "Space between and inside cards."; choices: [["compact", "Compact"], ["regular", "Regular"], ["comfortable", "Roomy"]] }
        LookSegs { key: "controlSize"; title: "Control size"; last: true; text: "Buttons, switches and fields."; choices: [["small", "Small"], ["regular", "Normal"], ["large", "Large"]] }
    }
    Card {
        width: page.cardWidth; title: "Buttons"; icon: "sliders"
        LookSegs { key: "buttonStyle"; title: "Style"; last: true; choices: [["soft", "Soft"], ["filled", "Filled"], ["outline", "Outline"]]
                   text: ({ soft: "A light fill and a thin border.", filled: "Filled with the primary colour.", outline: "Only a border, filled when you point at it." })[Theme.t.buttonStyle] }
    }
    Card {
        width: page.cardWidth; title: "Sliders and bars"; icon: "chart"
        LookSegs { key: "sliderSize"; title: "Slider thickness"; choices: [["slim", "Slim"], ["regular", "Middle"], ["bold", "Bold"]] }
        LookSegs { key: "sliderStyle"; title: "Slider fill"; text: "A gradient runs from the primary to the slider colour."; choices: [["solid", "Solid"], ["gradient", "Gradient"]] }
        LookSegs { key: "meterStyle"; title: "Bars"; last: true; text: "Stability and the comparisons in Statistics. Their colours are in Colors."; choices: [["gradient", "Fading"], ["solid", "One tone"]] }
    }
    Card {
        width: page.cardWidth; title: "States"; icon: "info"
        LookSlide { key: "disabledOpacity"; title: "Unavailable things"; unit: " %"; last: true; text: "How strongly settings that can't be used right now are faded." }
    }
}
