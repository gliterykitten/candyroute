// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import ".."

Rectangle {
    id: f
    property alias text: input.text
    property alias input: input
    property alias most: input.maximumLength
    property string hint: ""
    property string icon: ""
    signal accepted()
    signal edited()
    implicitWidth: 230; implicitHeight: Theme.ctl
    radius: Theme.r(9)
    border.width: Theme.line
    color: input.activeFocus ? Theme.t.panel : Theme.t.well
    border.color: input.activeFocus ? Theme.t.focus : Theme.t.line
    Image { id: ic; visible: f.icon.length > 0; source: visible ? Theme.icon(f.icon) : ""; x: 9; anchors.verticalCenter: parent.verticalCenter; width: 14; height: 14; sourceSize: Qt.size(28, 28) }
    TextInput {
        id: input
        anchors.left: parent.left; anchors.leftMargin: ic.visible ? 30 : 11; anchors.right: clear.left; anchors.rightMargin: 4; anchors.verticalCenter: parent.verticalCenter
        clip: true; selectByMouse: true; maximumLength: 200; activeFocusOnTab: true
        color: Theme.t.text; selectionColor: Theme.t.pink; selectedTextColor: Theme.t.onAccent
        font.family: Theme.t.labelFamily; font.pixelSize: Theme.fsSmall; font.weight: Theme.t.labelWeight
        onAccepted: f.accepted()
        onTextEdited: f.edited()
        onTextChanged: if (!activeFocus) cursorPosition = 0      // a long value shows its beginning
        onActiveFocusChanged: if (!activeFocus) cursorPosition = 0
        T { visible: !input.text.length; text: f.hint; kind: "dim"; color: Theme.t.textFaint; width: parent.width; elide: Text.ElideRight }
        Accessible.name: f.hint
    }
    Item {
        id: clear
        visible: input.text.length > 0 && (input.activeFocus || f.icon.length > 0)
        width: visible ? 24 : 6; height: 24
        anchors.right: parent.right; anchors.rightMargin: 3; anchors.verticalCenter: parent.verticalCenter
        Image { anchors.centerIn: parent; source: Theme.icon("close"); width: 10; height: 10; sourceSize: Qt.size(20, 20) }
        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { input.text = ""; f.edited(); f.accepted(); input.forceActiveFocus() } }
    }
}
