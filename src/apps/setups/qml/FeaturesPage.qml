// What a setup does, one row per feature, grouped by the part of the desktop.
// The rows come from the features' own files (docs/features.md): a new
// feature shows here without a change to this program.

import QtQuick

Flickable {
    id: page

    required property var setup
    required property var window

    readonly property var areas: {
        const found = []
        for (const feature of setup?.features ?? []) {
            let area = found.find(one => one.title === feature.area)
            if (area === undefined) {
                area = { title: feature.area, features: [] }
                found.push(area)
            }
            area.features.push(feature)
        }
        return found.sort((one, other) => one.title.localeCompare(other.title))
    }

    contentHeight: column.height + 16
    clip: true
    boundsBehavior: Flickable.StopAtBounds

    Column {
        id: column
        width: page.width

        Repeater {
            model: page.areas

            Column {
                id: area
                required property var modelData
                width: column.width

                Text {
                    topPadding: 14
                    bottomPadding: 4
                    text: area.modelData.title
                    color: page.window.secondaryColor
                    font.family: page.window.fontFamily
                    font.pixelSize: 11
                    font.bold: true
                }

                Repeater {
                    model: area.modelData.features

                    Item {
                        id: row
                        required property var modelData
                        readonly property var held: modelData.variants.find(one => one.name === modelData.chosen)
                        width: area.width
                        height: 50

                        Rectangle {
                            width: parent.width
                            height: 1
                            color: Qt.alpha(page.window.textColor, 0.1)
                        }
                        Column {
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width - choices.width - 20
                            spacing: 2
                            Text {
                                width: parent.width
                                elide: Text.ElideRight
                                text: row.modelData.title
                                color: page.window.textColor
                                font.family: page.window.fontFamily
                                font.pixelSize: 13
                            }
                            Text {
                                width: parent.width
                                elide: Text.ElideRight
                                // What the chosen one does, and which version it is from.
                                text: (row.held === undefined ? page.window.word("custom", "Set in the settings window")
                                        : row.held.summary || row.modelData.summary)
                                    + (row.held?.since ? "  ·  " + page.window.word("since", "as in %1").arg(row.held.since) : "")
                                color: page.window.secondaryColor
                                font.family: page.window.fontFamily
                                font.pixelSize: 11
                            }
                        }
                        Segments {
                            id: choices
                            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                            window: page.window
                            choices: row.modelData.variants
                            chosen: row.modelData.chosen
                            onPicked: name => setups.run(["pick", page.setup.name, row.modelData.name, name])
                        }
                    }
                }
            }
        }
    }
}
