// A row of choices of which one holds, joined into one control.

import QtQuick

Rectangle {
    id: segments

    // [{ name, title }], and the name of the one that holds.
    required property var choices
    required property string chosen
    required property var window
    signal picked(string name)

    implicitWidth: row.width + 4
    implicitHeight: 26
    radius: 6
    color: Qt.alpha(window.textColor, 0.09)

    Row {
        id: row
        x: 2
        y: 2

        Repeater {
            model: segments.choices

            Rectangle {
                id: segment
                required property var modelData
                readonly property bool holds: segments.chosen === modelData.name
                width: Math.max(56, label.implicitWidth + 24)
                height: segments.height - 4
                radius: 5
                color: holds ? segments.window.accentColor
                    : area.containsMouse ? Qt.alpha(segments.window.textColor, 0.08) : "transparent"

                Text {
                    id: label
                    anchors.centerIn: parent
                    text: segment.modelData.title
                    color: segment.holds ? segments.window.accentTextColor : segments.window.textColor
                    font.family: segments.window.fontFamily
                    font.pixelSize: 12
                }
                MouseArea {
                    id: area
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: !setups.busy
                    onClicked: {
                        if (!segment.holds) {
                            segments.picked(segment.modelData.name)
                        }
                    }
                }
            }
        }
    }
}
