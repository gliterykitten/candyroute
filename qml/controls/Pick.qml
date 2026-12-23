// SPDX-License-Identifier: GPL-3.0-or-later
// A drop-down list: [{id, text}]. The list opens above everything else and
// can be searched by typing when it is long.
import QtQuick
import CandyRoute 1.0
import ".."

Rectangle {
    id: p
    property var model: []
    property string current: ""
    property string hint: "Choose…"
    property string name: ""
    readonly property var item: { for (const m of model) if (m.id === current) return m; return null }
    signal picked(string id)
    signal opening()                  // the last moment to bring the model up to date
    implicitWidth: 230; implicitHeight: Theme.ctl
    radius: Theme.r(9)
    border.width: Theme.line
    color: ma.containsMouse || list.visible ? Theme.t.panelHi : Theme.t.panel
    border.color: list.visible ? Theme.t.focus : Theme.t.line
    T { anchors.left: parent.left; anchors.leftMargin: 11; anchors.right: ch.left; anchors.rightMargin: 6; anchors.verticalCenter: parent.verticalCenter
        text: p.item ? p.item.text : p.hint; kind: "button"; elide: Text.ElideRight; font.family: p.item && p.item.font && !Look.isSymbolFont(p.item.font) ? p.item.font : Theme.t.buttonFamily; color: p.item ? Theme.t.text : Theme.t.textDim }
    Image { id: ch; anchors.right: parent.right; anchors.rightMargin: 9; anchors.verticalCenter: parent.verticalCenter; source: Theme.icon("chevron"); width: 12; height: 12; sourceSize: Qt.size(24, 24); rotation: list.visible ? 180 : 0 }
    Press { id: ma; radius: p.radius; name: p.name || (p.item ? p.item.text : p.hint); onAct: list.visible ? list.close() : list.open(); Accessible.role: Accessible.ComboBox }

    MouseArea {      // covers the window while open, so a click elsewhere closes it
        id: list
        property string filter: ""
        readonly property var shown: p.model.filter(m => m.text.toLowerCase().indexOf(filter.toLowerCase()) >= 0)
        property rect box
        function open() {
            p.opening()
            const top = p.Window.contentItem
            parent = top
            const at = p.mapToItem(top, 0, 0), h = Math.min(300, p.model.length * Theme.ctl + 10 + (p.model.length > 9 ? Theme.ctl + 6 : 0))
            const below = at.y + p.height + 4
            box = Qt.rect(at.x, below + h > top.height - 8 && at.y - h - 4 > 8 ? at.y - h - 4 : Math.min(below, top.height - h - 8), p.width, h)
            filter = ""; visible = true
            find.text = ""
            if (find.visible) find.input.forceActiveFocus(); else view.forceActiveFocus()
            view.currentIndex = Math.max(0, p.model.findIndex(m => m.id === p.current))
            view.positionViewAtIndex(view.currentIndex, ListView.Center)
        }
        function close() { visible = false; ma.forceActiveFocus() }
        function choose(i) { const m = shown[i]; close(); if (m) p.picked(m.id) }
        visible: false
        anchors.fill: parent
        z: 900
        onClicked: close()
        onWheel: (w) => w.accepted = true
        Keys.onEscapePressed: close()
        Keys.onUpPressed: view.decrementCurrentIndex()
        Keys.onDownPressed: view.incrementCurrentIndex()
        Keys.onReturnPressed: choose(view.currentIndex)
        Keys.onEnterPressed: choose(view.currentIndex)
        Rectangle {
            x: list.box.x; y: list.box.y; width: list.box.width; height: list.box.height
            radius: Theme.r(11); color: Theme.t.panelHi; border.color: Theme.t.line
            Shade { radius: parent.radius }
            MouseArea { anchors.fill: parent }
            Field { id: find; visible: p.model.length > 9; x: 5; y: 5; width: parent.width - 10; icon: "search"; hint: "Type to find"; onEdited: { list.filter = text; view.currentIndex = 0 } onAccepted: list.choose(view.currentIndex) }
            ListView {
                id: view
                anchors.fill: parent; anchors.margins: 5; anchors.topMargin: find.visible ? Theme.ctl + 11 : 5
                clip: true; boundsBehavior: Flickable.StopAtBounds
                model: list.shown
                highlightMoveDuration: 0
                delegate: Rectangle {
                    required property var modelData
                    required property int index
                    Accessible.role: Accessible.ListItem; Accessible.name: modelData.text; Accessible.onPressAction: list.choose(index)
                    width: view.width; height: Theme.ctl
                    radius: Theme.r(8)
                    color: ListView.isCurrentItem ? Theme.t.raised : "transparent"
                    T { anchors.left: parent.left; anchors.leftMargin: 9; anchors.right: tick.left; anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideRight
                        text: parent.modelData.text; font.pixelSize: Theme.fsSmall; font.family: parent.modelData.font && !Look.isSymbolFont(parent.modelData.font) ? parent.modelData.font : Theme.t.bodyFamily; color: parent.modelData.id === p.current ? Theme.t.roseText : Theme.t.text }
                    Image { id: tick; anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter; width: 13; height: 13; sourceSize: Qt.size(26, 26); source: Theme.icon("check"); visible: parent.modelData.id === p.current }
                    MouseArea { anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onEntered: view.currentIndex = parent.index; onClicked: list.choose(parent.index) }
                }
            }
        }
    }
}
