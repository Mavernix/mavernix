// A one-line field.

import QtQuick

Rectangle {
    id: field

    required property var window
    property alias text: input.text
    property alias input: input
    property string placeholder: ""
    signal accepted()

    implicitWidth: 260
    implicitHeight: 26
    radius: 4
    color: window.fieldColor
    border.color: input.activeFocus ? window.accentColor : Qt.alpha(window.textColor, 0.25)
    border.width: 1

    TextInput {
        id: input
        anchors { fill: parent; leftMargin: 8; rightMargin: 8 }
        verticalAlignment: TextInput.AlignVCenter
        clip: true
        maximumLength: 60
        selectByMouse: true
        color: field.window.textColor
        selectionColor: field.window.accentColor
        selectedTextColor: field.window.accentTextColor
        font.family: field.window.fontFamily
        font.pixelSize: 12
        onAccepted: field.accepted()
    }
    Text {
        anchors { left: parent.left; leftMargin: 8; verticalCenter: parent.verticalCenter }
        visible: input.text === ""
        text: field.placeholder
        color: field.window.secondaryColor
        font: input.font
    }
}
