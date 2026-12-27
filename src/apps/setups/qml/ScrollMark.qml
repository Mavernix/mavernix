// Where a list stands, while there is more of it than fits.

import QtQuick

Rectangle {
    required property var list
    required property var window

    visible: list.visibleArea.heightRatio < 1
    x: list.x + list.width - 9
    y: list.y + 2 + list.visibleArea.yPosition * (list.height - 4)
    width: 7
    height: list.visibleArea.heightRatio * (list.height - 4)
    radius: 3.5
    color: Qt.alpha(window.textColor, 0.4)
}
