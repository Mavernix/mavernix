// One of the theme's controls ([controls.*]) as its picture for a state,
// stretched sideways only: it keeps the height it was drawn for. A theme
// without the picture gets a plain box in its colours.

import QtQuick
import "../../../shell" as Shell

Item {
    id: box

    // Such as settings.theme.controls.popup_button; undefined for none.
    required property var look
    required property var window
    property string state_name: "normal"
    // For the plain box.
    property color plainColor: window.baseColor
    property int plainHeight: 22

    readonly property bool hasPicture: look?.normal !== undefined
    readonly property string file: hasPicture ? (look[state_name] ?? look.normal) : ""
    readonly property var slice: look?.slice ?? [0, 0, 0, 0]
    // Toolkits centre a label between the strips (docs/themes/).
    readonly property real labelMiddle: hasPicture ? (slice[0] + implicitHeight - slice[2]) / 2 : implicitHeight / 2

    implicitHeight: hasPicture ? size.implicitHeight : plainHeight

    // Only read for the picture's own height.
    Image {
        id: size
        visible: false
        source: box.hasPicture ? "file://" + box.window.themeDirectory + "/" + box.look.normal : ""
    }
    Shell.Fill {
        anchors.fill: parent
        visible: box.hasPicture
        themeDirectory: box.window.themeDirectory
        fill: box.hasPicture ? { image: box.file, slice: box.slice } : ({})
    }
    Rectangle {
        anchors.fill: parent
        visible: !box.hasPicture
        radius: 3
        color: box.plainColor
        border.width: 1
        border.color: Qt.alpha(box.window.textColor, 0.3)
    }
}
