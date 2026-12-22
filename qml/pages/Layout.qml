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
        LookToggle { key: "dashRoutes"; title: "Routes on the dashboard"; enabled: Theme.t.dashboard !== "focus" }
        LookToggle { key: "dashGames"; title: "Your games"; enabled: Theme.t.dashboard !== "focus"; last: true }
    }
    Card {
        width: parent.width; title: "Panels"; icon: "layout"
        LookSegs { key: "sidebar"; title: "Sidebar"; choices: [["full", "Names"], ["icons", "Only icons"]] }
        LookSlide { key: "sidebarWidth"; title: "Sidebar width"; unit: " px"; step: 2; enabled: Theme.t.sidebar === "full" }
        LookSlide { key: "contentMaxWidth"; title: "Page width"; step: 20; format: (v) => v < 20 ? "Full" : Math.max(600, Math.round(v)) + " px"; text: "On wide screens the page stays this wide, in the middle. All the way left: as wide as the window." }
        LookSlide { key: "cardMinWidth"; title: "Card width"; unit: " px"; step: 10; last: true; text: "The dashboard and Games put cards side by side when each can be at least this wide." }
    }
    Card {
        width: parent.width; title: "Interface size"; icon: "type"; subtitle: "Saved at once, used when CandyRoute starts"
        Opt { last: true; title: "Size of everything"; text: "Makes text, buttons and spacing bigger or smaller together."
              Segs { model: [90, 100, 125, 150, 175].map(n => ({ id: String(n), text: n + " %" })); current: String(Store.prefs.uiSize); onPicked: (id) => Store.setPref("uiSize", Number(id)) } }
        Rectangle {
            visible: Store.prefs.uiSize !== Store.sizeAtStart
            width: parent.width; height: Math.max(rs.height, rt.height) + 16; radius: Theme.r(12); color: Theme.alpha(Theme.t.pink, 0.45); border.color: Theme.alpha(Theme.t.hot, 0.5)
            T { id: rt; x: 14; anchors.verticalCenter: parent.verticalCenter; width: parent.width - rs.width - 40; wrapMode: Text.WordWrap; text: "The new size is used after CandyRoute restarts."; color: Theme.t.text }
            Btn { id: rs; anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter; primary: true; icon: "refresh"; text: "Restart CandyRoute"
                  onClicked: if (Optimizer.state !== "idle") Store.say("Stop optimizing first, so your game keeps its connection."); else Store.restart() }
        }
    }
}
