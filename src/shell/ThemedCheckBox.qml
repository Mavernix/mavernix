// A tick box from the theme's [controls.checkbox], for the shell's own
// panels; drawn plainly when the theme has no pictures of one.

import QtQuick

Item {
    id: checkBox

    required property var settings
    property bool checked: false
    // For the plain one.
    property color ink: "#ffffff"
    signal clicked()

    readonly property var look: settings.theme.controls?.checkbox
    readonly property var pictures: look?.[checked ? "on" : "off"]

    implicitWidth: look?.size?.[0] ?? 16
    implicitHeight: look?.size?.[1] ?? 16

    Image {
        anchors.centerIn: parent
        visible: checkBox.pictures !== undefined
        source: visible ? "file://" + checkBox.settings.theme_directory + "/"
            + ((area.pressed ? checkBox.pictures.pressed : undefined) ?? checkBox.pictures.normal) : ""
    }
    Rectangle {
        anchors.fill: parent
        visible: checkBox.pictures === undefined
        radius: 2
        color: "transparent"
        border.color: checkBox.ink
        Text {
            anchors.centerIn: parent
            visible: checkBox.checked
            text: "✓"
            color: checkBox.ink
            font.pixelSize: 11
        }
    }
    MouseArea {
        id: area
        anchors { fill: parent; margins: -6 }
        onClicked: checkBox.clicked()
    }
}
