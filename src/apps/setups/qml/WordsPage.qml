// The names of things ([strings] in the desktop config): the neutral ones,
// and what this setup calls them, to type or to load from a file.

import QtQuick
import Qt.labs.platform as Platform

Item {
    id: page

    required property var setup
    required property var window

    // What was typed and not applied yet, by name.
    property var typed: ({})
    // Dropped once other words hold, or for another setup; not whenever the
    // list is read anew, as it is each time the window comes to the front.
    readonly property string held: JSON.stringify([setup?.name, setup?.strings])
    onHeldChanged: typed = ({})

    Flickable {
        anchors { fill: parent; bottomMargin: 38 }
        contentHeight: column.height
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: column
            width: parent.width
            topPadding: 10

            Text {
                width: column.width - 36
                x: 18
                bottomPadding: 8
                wrapMode: Text.Wrap
                text: page.window.word("words_note", "System words for this setup. To rename individual apps, open Icons.")
                color: page.window.secondaryColor
                font.family: page.window.fontFamily
                font.pixelSize: page.window.smallFontSize
            }

            Repeater {
                model: Object.keys(page.setup?.strings ?? ({}))

                Item {
                    id: row
                    required property string modelData
                    readonly property var word: page.setup?.strings[modelData] ?? ({})
                    width: column.width
                    height: 32

                    Text {
                        width: 160 - 8
                        anchors.verticalCenter: parent.verticalCenter
                        horizontalAlignment: Text.AlignRight
                        elide: Text.ElideRight
                        text: (row.word.neutral ?? "") + ":"
                        color: page.window.textColor
                        font.family: page.window.fontFamily
                        font.pixelSize: page.window.fontSize
                    }
                    TextField {
                        x: 160
                        width: parent.width - 180
                        anchors.verticalCenter: parent.verticalCenter
                        window: page.window
                        text: page.typed[row.modelData] ?? row.word.text ?? ""
                        placeholder: row.word.original ?? ""
                        input.onTextEdited: page.typed = Object.assign({}, page.typed, { [row.modelData]: text })
                        onAccepted: page.apply()
                    }
                }
            }
        }
    }

    function apply() {
        if (Object.keys(typed).length > 0) {
            setups.run(["strings", setup.name, JSON.stringify(typed)])
        }
    }

    Row {
        anchors { bottom: parent.bottom; right: parent.right }
        spacing: page.window.buttonGap
        ThemedButton {
            window: page.window
            text: page.window.word("load_file", "Load File…")
            enabled: !setups.busy
            onClicked: opening.open()
        }
        ThemedButton {
            window: page.window
            text: page.window.word("save_file", "Save File…")
            enabled: !setups.busy
            onClicked: saving.open()
        }
        ThemedButton {
            window: page.window
            text: page.window.word("apply", "Apply")
            enabled: !setups.busy && Object.keys(page.typed).length > 0
            onClicked: page.apply()
        }
    }

    Platform.FileDialog {
        id: opening
        title: page.window.word("load_title", "Choose a File of Words")
        nameFilters: ["TOML (*.toml)"]
        onAccepted: setups.run(["load-strings", page.setup.name, setups.pathOf(file)])
    }
    Platform.FileDialog {
        id: saving
        fileMode: Platform.FileDialog.SaveFile
        defaultSuffix: "toml"
        title: page.window.word("save_title", "Save These Words")
        nameFilters: ["TOML (*.toml)"]
        onAccepted: setups.run(["save-strings", page.setup.name, setups.pathOf(file)])
    }
}
