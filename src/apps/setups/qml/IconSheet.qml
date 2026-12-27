// Chooses an icon of the icon theme for one program, by its look and name.

import QtQuick

Sheet {
    id: sheet

    property string picked: ""
    property string wanted: ""
    readonly property var names: {
        // Read when it is first needed: there are thousands.
        if (!open) {
            return []
        }
        const text = wanted.trim().toLowerCase()
        return programs.iconNames().filter(name => name.toLowerCase().includes(text))
    }

    boxWidth: 520
    answerable: picked !== ""
    title: window.word("icon_question", "Choose an icon for %1").arg(window.iconFor?.name ?? "")
    action: window.word("choose", "Choose")
    onOpenChanged: {
        if (open) {
            picked = ""
            search.text = ""
            Qt.callLater(search.input.forceActiveFocus)
        }
    }

    TextField {
        id: search
        window: sheet.window
        width: parent.width
        placeholder: sheet.window.word("search", "Search")
        onTextChanged: sheet.wanted = text
        onAccepted: sheet.accept()
    }
    Item {
        width: 1
        height: 8
    }
    Well {
        width: parent.width
        height: 290
        window: sheet.window
        GridView {
            id: grid
            anchors { fill: parent; margins: 4 }
            cellWidth: Math.floor((width - 8) / 5)
            cellHeight: 78
            boundsBehavior: Flickable.StopAtBounds
            model: sheet.names
            delegate: Item {
                id: cell
                required property string modelData
                readonly property bool holds: modelData === sheet.picked
                width: grid.cellWidth
                height: grid.cellHeight
                SelectedFill {
                    anchors { fill: parent; margins: 2 }
                    visible: cell.holds
                    window: sheet.window
                }
                Image {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 6
                    sourceSize { width: 48; height: 48 }
                    source: programs.picture(cell.modelData)
                }
                Text {
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 5 }
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideMiddle
                    textFormat: Text.PlainText
                    text: cell.modelData
                    color: cell.holds ? sheet.window.accentTextColor : sheet.window.textColor
                    font.family: sheet.window.fontFamily
                    font.pixelSize: sheet.window.smallFontSize
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: sheet.picked = cell.modelData
                    onDoubleClicked: sheet.accept()
                }
            }
        }
        ScrollMark {
            list: grid
            window: sheet.window
        }
    }
}
