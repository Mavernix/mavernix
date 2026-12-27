// A framed list area, as lists have in a window.

import QtQuick

Rectangle {
    required property var window
    default property alias content: inside.data

    color: window.baseColor
    border.width: 1
    border.color: window.lineColor

    Item {
        id: inside
        anchors { fill: parent; margins: 1 }
        clip: true
    }
}
