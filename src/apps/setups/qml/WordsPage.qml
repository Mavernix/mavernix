// The names of things ([strings] in the desktop config): the neutral ones,
// and what this setup calls them, to type or to load from a file.

import QtQuick
import Qt.labs.platform as Platform
import "../../../shell" as Shell

Item {
    id: page

    required property var setup
    required property var window

    // What was typed and not applied yet, by name.
    property var typed: ({})
    onSetupChanged: typed = ({})

    Flickable {
        anchors { fill: parent; bottomMargin: 44 }
        contentHeight: column.height
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: column
            width: parent.width
            topPadding: 10

            Repeater {
                model: Object.keys(page.setup?.strings ?? ({}))

                Item {
                    id: row
                    required property string modelData
                    readonly property var word: page.setup?.strings[modelData] ?? ({})
                    width: column.width
                    height: 36

                    Text {
                        width: 220
                        anchors.verticalCenter: parent.verticalCenter
                        horizontalAlignment: Text.AlignRight
                        elide: Text.ElideRight
                        text: row.word.neutral ?? ""
                        color: page.window.textColor
                        font.family: page.window.fontFamily
                        font.pixelSize: 12
                    }
                    TextField {
                        x: 236
                        width: 300
                        anchors.verticalCenter: parent.verticalCenter
                        window: page.window
                        text: row.word.text ?? ""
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
        anchors { bottom: parent.bottom; bottomMargin: 8; right: parent.right }
        spacing: 8
        Shell.PushButton {
            looks: page.window.buttonLooks
            fonts: page.window.fonts
            themeDirectory: page.window.themeDirectory
            width: wantedWidth
            text: page.window.word("load_file", "Load File…")
            enabled: !setups.busy
            onClicked: opening.open()
        }
        Shell.PushButton {
            looks: page.window.buttonLooks
            fonts: page.window.fonts
            themeDirectory: page.window.themeDirectory
            width: wantedWidth
            text: page.window.word("save_file", "Save File…")
            enabled: !setups.busy
            onClicked: saving.open()
        }
        Shell.PushButton {
            looks: page.window.buttonLooks
            fonts: page.window.fonts
            themeDirectory: page.window.themeDirectory
            width: wantedWidth
            opacity: enabled ? 1 : 0.45
            isDefault: enabled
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
