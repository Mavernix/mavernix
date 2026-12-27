// A tick box with its text.

import QtQuick

Item {
    id: checkBox

    required property var window
    required property string text
    property bool checked: false
    signal clicked()

    readonly property var look: window.controls.checkbox
    readonly property var pictures: look?.[checked ? "on" : "off"]

    implicitWidth: label.x + label.implicitWidth
    implicitHeight: Math.max(20, box.height)

    Item {
        id: box
        width: checkBox.look?.size?.[0] ?? 14
        height: checkBox.look?.size?.[1] ?? 14
        anchors.verticalCenter: parent.verticalCenter

        Image {
            anchors.centerIn: parent
            visible: checkBox.pictures !== undefined
            source: visible ? "file://" + checkBox.window.themeDirectory + "/"
                + ((!checkBox.enabled ? checkBox.pictures.disabled : area.pressed ? checkBox.pictures.pressed : undefined)
                    ?? checkBox.pictures.normal) : ""
        }
        Rectangle {
            anchors.fill: parent
            visible: checkBox.pictures === undefined
            radius: 2
            color: checkBox.checked ? checkBox.window.accentColor : checkBox.window.baseColor
            border.width: 1
            border.color: Qt.alpha(checkBox.window.textColor, 0.4)
            Text {
                anchors.centerIn: parent
                visible: checkBox.checked
                text: "✓"
                color: checkBox.window.accentTextColor
                font.pixelSize: 11
            }
        }
    }
    Text {
        id: label
        x: box.width + 4
        anchors.verticalCenter: parent.verticalCenter
        text: checkBox.text
        color: checkBox.window.textColor
        opacity: checkBox.enabled ? 1 : 0.5
        font.family: checkBox.window.fontFamily
        font.pixelSize: checkBox.window.fontSize
    }
    MouseArea {
        id: area
        anchors.fill: parent
        onClicked: checkBox.clicked()
    }
}
