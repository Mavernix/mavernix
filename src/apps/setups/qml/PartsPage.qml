// What this setup borrows from other themes: for each part a tile per theme
// that is installed, the setup's own first. A press takes the part from there.

import QtQuick
import "../../../shell" as Shell

Flickable {
    id: page

    required property var setup
    required property var window

    contentHeight: column.height
    clip: true
    boundsBehavior: Flickable.StopAtBounds

    component Words: Text {
        color: page.window.textColor
        font.family: page.window.fontFamily
        font.pixelSize: page.window.fontSize
        elide: Text.ElideRight
    }

    Column {
        id: column
        width: parent.width
        spacing: 18

        Repeater {
            // By number, so that a press does not make every tile anew.
            model: page.setup?.parts?.length ?? 0

            Column {
                id: part
                required property int index
                readonly property var held: page.setup?.parts[index] ?? ({ name: "", title: "", summary: "", chosen: "", choices: [] })
                width: column.width
                spacing: 8

                Words {
                    width: parent.width
                    font.bold: true
                    text: page.window.word("part_" + part.held.name, part.held.title)
                }
                Words {
                    width: parent.width
                    wrapMode: Text.Wrap
                    color: page.window.secondaryColor
                    font.pixelSize: page.window.smallFontSize
                    text: part.held.choices.length > 1
                        ? page.window.word("part_" + part.held.name + "_note", part.held.summary)
                        : page.window.word("no_lenders", "Import another theme with the Theme Installer to borrow from it.")
                }

                Flow {
                    width: parent.width
                    spacing: 10

                    Repeater {
                        model: part.held.choices.length

                        Item {
                            id: tile
                            required property int index
                            readonly property var choice: part.held.choices[index]
                                ?? ({ name: "", title: "", theme_directory: "" })
                            readonly property bool holds: part.held.chosen === choice.name
                            width: 150
                            height: 78
                            opacity: setups.busy && !holds ? 0.6 : 1

                            Rectangle {
                                width: parent.width
                                height: 50
                                radius: 6
                                color: Qt.alpha(page.window.textColor, 0.05)
                                border.width: tile.holds ? 2 : 1
                                border.color: tile.holds ? page.window.accentColor : Qt.alpha(page.window.textColor, 0.2)

                                PartPicture {
                                    anchors { fill: parent; margins: 8 }
                                    kind: part.held.name
                                    look: tile.choice
                                    preview: page.setup?.preview ?? ({})
                                }
                            }
                            Words {
                                anchors.bottom: parent.bottom
                                width: parent.width
                                horizontalAlignment: Text.AlignHCenter
                                font.pixelSize: page.window.smallFontSize
                                font.bold: tile.holds
                                text: tile.choice.name === ""
                                    ? page.window.word("own_part", "This theme’s own") : tile.choice.title
                            }
                            MouseArea {
                                anchors.fill: parent
                                enabled: !setups.busy && !tile.holds
                                onClicked: setups.run(["part", page.setup.name, part.held.name, tile.choice.name])
                            }
                        }
                    }
                }
            }
        }
    }
}
