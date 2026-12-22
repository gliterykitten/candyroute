// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import CandyRoute 1.0
import ".."
import "../controls"

Page {
    id: page
    Card {
        width: parent.width; title: "Dashboard"; icon: "home"; main: true
        LookSegs { key: "dashboard"; title: "Arrangement"; text: ({ spotlight: "Your game on top, everything else below.", columns: "Your game on the left, everything else beside it.", focus: "Only your game and the button." })[Theme.t.dashboard]
                   choices: [["spotlight", "Spotlight"], ["columns", "Columns"], ["focus", "Focus"]] }
        LookToggle { key: "dashNumbers"; title: "Ping, jitter, loss and stability" }
        LookToggle { key: "dashChart"; title: "Live chart"; enabled: Theme.t.dashboard !== "focus" }
        LookToggle { key: "dashRoutes"; title: "Routes"; enabled: Theme.t.dashboard !== "focus" }
        LookToggle { key: "dashGames"; title: "Your games"; enabled: Theme.t.dashboard !== "focus"; last: true }
    }
    Card {
        width: parent.width; title: "Window"; icon: "layout"
        LookSegs { key: "sidebar"; title: "Sidebar"; choices: [["full", "Names"], ["icons", "Only icons"]] }
        LookSlide { key: "sidebarWidth"; title: "Sidebar width"; unit: " px"; enabled: Theme.t.sidebar === "full" }
        LookSegs { key: "density"; title: "Spacing"; choices: [["compact", "Compact"], ["regular", "Regular"], ["roomy", "Roomy"]] }
        LookSegs { key: "buttons"; title: "Buttons"; last: true; choices: [["soft", "Soft"], ["filled", "Filled"], ["outline", "Outline"]] }
    }
    Card {
        width: parent.width; title: "Text"; icon: "pencil"
        Opt { title: "Font"; Pick { model: Look.fonts.map(f => ({ id: f, text: f })); current: Theme.t.font; onPicked: (id) => Look.put("font", id) } }
        LookSlide { key: "textSize"; title: "Text size"; unit: " px" }
        LookSlide { key: "headingScale"; title: "Headings"; unit: " %"; last: true }
    }
}
