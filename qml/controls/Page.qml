// SPDX-License-Identifier: GPL-3.0-or-later
// A page that scrolls. What is put inside stacks vertically.
import QtQuick
import ".."

Flickable {
    id: page
    default property alias content: col.data
    readonly property real innerWidth: col.width
    function columns(min) { return Math.max(1, Math.floor((innerWidth + Theme.gap) / (min * Theme.t.cardMinWidth / 340 + Theme.gap))) }
    function share(n) { return Math.floor((innerWidth - (n - 1) * Theme.gap) / n) }
    contentHeight: col.implicitHeight + 14
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    Column { id: col; x: 6; y: 4; width: page.width - 20; spacing: Theme.gap }
    Rectangle {
        parent: page
        visible: page.contentHeight > page.height + 1
        anchors.right: parent.right; anchors.rightMargin: 2
        y: page.visibleArea.yPosition * page.height; height: page.visibleArea.heightRatio * page.height
        width: 4; radius: 2; color: Theme.alpha(Theme.t.hot, 0.45)
    }
}
