// SPDX-License-Identifier: GPL-3.0-or-later
// Text in one of the app's styles. Customize > Typography has a font, size
// and weight for each family of them.
import QtQuick
import ".."

Text {
    property string kind: "body"     // body, strong, dim, tiny, button, title (cards), page, hero, value
    readonly property bool heading: kind === "title" || kind === "page" || kind === "hero" || kind === "value"
    readonly property bool label: kind === "dim" || kind === "tiny"
    color: heading ? Theme.t.plum : label ? Theme.t.textDim : Theme.t.text
    font.family: heading ? Theme.t.headingFamily : label ? Theme.t.labelFamily : kind === "button" ? Theme.t.buttonFamily : Theme.t.bodyFamily
    font.pixelSize: kind === "title" ? Theme.head(1.5) : kind === "page" ? Theme.head(5) : kind === "hero" ? Theme.head(10) : kind === "value" ? Theme.head(7)
                    : kind === "tiny" ? Theme.fsTiny : kind === "dim" ? Theme.fsSmall : kind === "button" ? Theme.t.buttonSize : Theme.fs
    font.weight: heading ? Theme.t.headingWeight : label ? Theme.t.labelWeight : kind === "button" ? Theme.t.buttonWeight : kind === "strong" ? Theme.medium : Theme.t.bodyWeight
    textFormat: Text.PlainText
}
