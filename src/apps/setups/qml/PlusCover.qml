// The empty cover with a big plus, for a setup that is not there yet.

import QtQuick

Item {
    id: plus

    required property var window
    signal clicked()

    // Its lower edge is the floor the covers stand on.
    component Plate: Rectangle {
        width: plus.width
        height: plus.width
        radius: 8
        color: area.pressed ? "#303030" : area.containsMouse ? "#262626" : "#141414"
        border.width: 2
        border.color: area.containsMouse ? "#b0b0b0" : "#6a6a6a"
        Rectangle {
            anchors.centerIn: parent
            width: parent.width * 0.46
            height: parent.width * 0.09
            radius: 2
            color: area.containsMouse ? "#ffffff" : "#c4c4c4"
        }
        Rectangle {
            anchors.centerIn: parent
            width: parent.width * 0.09
            height: parent.width * 0.46
            radius: 2
            color: area.containsMouse ? "#ffffff" : "#c4c4c4"
        }
    }

    height: width

    Plate {}
    Plate {
        y: plus.height + 1
        Rectangle {
            anchors { fill: parent; margins: -1 }
            gradient: Gradient {
                GradientStop { position: 0; color: "#a0000000" }
                GradientStop { position: 0.55; color: "#ff000000" }
            }
        }
    }
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        onClicked: plus.clicked()
    }
}
