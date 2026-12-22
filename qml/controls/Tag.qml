// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import ".."

Rectangle {
    property alias text: t.text
    property string tone: "soft"     // soft, on, alert
    implicitWidth: t.implicitWidth + 16; implicitHeight: t.implicitHeight + 6
    radius: height / 2
    color: tone === "on" ? Theme.t.pink : tone === "alert" ? Theme.alpha(Theme.t.rose, 0.14) : Theme.alpha(Theme.t.lavender, 0.45)
    T { id: t; anchors.centerIn: parent; kind: "tiny"; font.weight: Font.Medium; color: parent.tone === "on" ? Theme.t.onAccent : parent.tone === "alert" ? Theme.t.rose : Theme.t.lilacText }
}
