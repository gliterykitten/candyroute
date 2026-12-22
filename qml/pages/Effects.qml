// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import CandyRoute 1.0
import ".."
import "../controls"

Studio {
    id: page
    Card {
        width: page.cardWidth; title: "See-through"; icon: "drop"; main: true
        LookSlide { key: "windowOpacity"; title: "Window opacity"; unit: " %"; text: "Below 100 the desktop shows through. KDE Plasma and Hyprland can blur it." }
        LookSlide { key: "panelOpacity"; title: "Card opacity"; unit: " %"; last: true; text: "Lets the background show through the cards. Colors warns you when text gets hard to read." }
    }
    Card {
        width: page.cardWidth; title: "Decorations"; icon: "candy"
        LookToggle { key: "decorations"; title: "Candies"; text: "Small candies on the dashboard." }
        LookToggle { key: "wash"; title: "Colour glow"; last: true; text: "A soft glow of the primary colour in the top corner of the window." }
    }
    Card {
        width: page.cardWidth; title: "Motion"; icon: "sparkle"
        LookSegs { key: "motion"; title: "Animations"; choices: [["full", "Full"], ["reduced", "Reduced"], ["off", "Off"]]
                   text: ({ full: "Gentle fades and slides when things change. Nothing moves while you aren't doing anything.", reduced: "Transitions are quicker and shorter.", off: "Everything changes instantly." })[Theme.t.motion] }
        LookSlide { key: "speed"; title: "Speed"; unit: " %"; last: true; enabled: Theme.t.motion !== "off" }
    }
}
