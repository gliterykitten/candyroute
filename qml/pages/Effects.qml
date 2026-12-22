// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import CandyRoute 1.0
import ".."
import "../controls"

Page {
    Card {
        width: parent.width; title: "Animations"; icon: "sparkle"; main: true; subtitle: "Nothing moves while you aren't touching it, so animations cost nothing while you play."
        LookSegs { key: "motion"; title: "Style"; choices: [["full", "Lively"], ["gentle", "Gentle"], ["off", "Off"]] }
        LookSlide { key: "speed"; title: "Speed"; unit: " %"; last: true; enabled: Theme.t.motion !== "off" }
    }
    Card {
        width: parent.width; title: "Window"; icon: "layout"
        LookSlide { key: "windowOpacity"; title: "Window opacity"; unit: " %"; text: "Below 100 the desktop shows through. Hyprland and KWin can blur it." }
        LookSlide { key: "cardOpacity"; title: "Card opacity"; unit: " %"; text: "Lets your background show through the cards." }
        LookToggle { key: "gradientFills"; title: "Gradients in buttons and sliders" }
        LookToggle { key: "candies"; title: "Candies on the dashboard"; last: true }
    }
}
