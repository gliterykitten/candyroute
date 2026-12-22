// SPDX-License-Identifier: GPL-3.0-or-later
// What may be hard to read, or missing, in the look on screen.
import QtQuick
import CandyRoute 1.0
import ".."

Card {
    visible: Look.issues.length > 0
    title: "Readability"; icon: "info"
    Repeater { model: Look.issues; T { required property string modelData; width: parent.width; wrapMode: Text.WordWrap; text: "• " + modelData } }
}
