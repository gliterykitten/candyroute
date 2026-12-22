// SPDX-License-Identifier: GPL-3.0-or-later
// Text in one of the app's styles.
import QtQuick
import ".."

Text {
    property string kind: "body"     // body, strong, dim, tiny, title (cards), page, hero, value
    readonly property bool heading: kind === "title" || kind === "page" || kind === "hero" || kind === "value"
    color: heading ? Theme.t.heading : kind === "dim" || kind === "tiny" ? Theme.t.dim : Theme.t.text
    font.family: Theme.font
    font.pixelSize: kind === "title" ? Theme.head(1.5) : kind === "page" ? Theme.head(5) : kind === "hero" ? Theme.head(10) : kind === "value" ? Theme.head(7)
                    : kind === "tiny" ? Theme.fsTiny : kind === "dim" ? Theme.fsSmall : Theme.fs
    font.weight: heading ? Font.DemiBold : kind === "strong" ? Font.Medium : Font.Normal
    textFormat: Text.PlainText
}
