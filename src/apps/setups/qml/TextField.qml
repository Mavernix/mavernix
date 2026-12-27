// A one-line field.

import QtQuick

Item {
    id: field

    required property var window
    property alias text: input.text
    property alias input: input
    property string placeholder: ""
    signal accepted()

    implicitWidth: 260
    implicitHeight: box.implicitHeight

    // The ring around the field that is typed in.
    Rectangle {
        anchors { fill: parent; margins: -3 }
        visible: input.activeFocus
        radius: 4
        color: Qt.alpha(field.window.accentColor, 0.55)
    }
    ControlBox {
        id: box
        anchors.fill: parent
        look: field.window.controls.text_field
        window: field.window
    }
    TextInput {
        id: input
        anchors { fill: parent; leftMargin: 5; rightMargin: 5 }
        verticalAlignment: TextInput.AlignVCenter
        clip: true
        maximumLength: 60
        selectByMouse: true
        color: field.window.textColor
        selectionColor: field.window.accentColor
        selectedTextColor: field.window.accentTextColor
        font.family: field.window.fontFamily
        font.pixelSize: field.window.fontSize
        onAccepted: field.accepted()
    }
    Text {
        anchors { left: parent.left; leftMargin: 5; verticalCenter: parent.verticalCenter }
        visible: input.text === ""
        text: field.placeholder
        color: field.window.secondaryColor
        font: input.font
    }
}
