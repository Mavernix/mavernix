// What a setup's file would add, before it does: its theme, what is not to be
// had here and what takes its place, and the name it gets.

import QtQuick

Sheet {
    id: sheet

    // What setups.py's `inspect` found.
    property var found: ({})
    readonly property var notes: found.notes ?? []

    boxWidth: 460
    wantsName: true
    title: window.word("import_question", "Add the setup “%1”?").arg(found.title ?? "")
    text: [
        found.description ?? "",
        window.word("import_theme", "Theme: %1.").arg(found.theme ?? ""),
        found.behaves_as ? window.word("import_behaves", "Behaves as %1.").arg(found.behaves_as) : "",
        found.icons > 0 ? window.word("import_icons", "App icons: %1.").arg(found.icons) : ""
    ].filter(one => one !== "").join(" ")
    placeholder: window.word("copy_name", "Name")
    action: window.word("import", "Import")
    onOpenChanged: {
        if (open) {
            nameText = found.title ?? ""
        }
    }

    Text {
        visible: sheet.notes.length > 0
        text: sheet.window.word("import_notes", "Different here:")
        color: sheet.window.textColor
        font.family: sheet.window.fontFamily
        font.pixelSize: sheet.window.smallFontSize
        font.bold: true
    }
    Item {
        visible: sheet.notes.length > 0
        width: parent.width
        height: Math.min(150, lines.height) + 8
        Flickable {
            id: list
            y: 4
            width: parent.width
            height: parent.height - 8
            contentHeight: lines.height
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            Column {
                id: lines
                width: parent.width - 12
                spacing: 4
                Repeater {
                    model: sheet.notes
                    Text {
                        required property string modelData
                        width: lines.width
                        wrapMode: Text.Wrap
                        textFormat: Text.PlainText
                        text: "•  " + modelData
                        color: sheet.window.textColor
                        font.family: sheet.window.fontFamily
                        font.pixelSize: sheet.window.smallFontSize
                    }
                }
            }
        }
        ScrollMark {
            list: list
            window: sheet.window
        }
    }
}
