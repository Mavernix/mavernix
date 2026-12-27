// A setup in the gallery: its picture, its name and whether it is in use.

import QtQuick

Item {
    id: card

    required property var setup
    required property var window
    property bool selected: false
    // Under the name; the gallery says which one is in use.
    property string note: ""
    property int pictureWidth: 176
    property alias original: picture.original
    signal clicked()
    signal doubleClicked()

    width: pictureWidth + 28
    height: picture.height + 60

    // As a folder marks an icon: a plate behind the picture, and the name
    // on the highlight colour.
    Rectangle {
        anchors { fill: picture; margins: -6 }
        visible: card.selected
        radius: 5
        color: Qt.alpha(card.window.textColor, 0.18)
    }
    SetupPicture {
        id: picture
        x: 14
        y: 12
        width: card.pictureWidth
        setup: card.setup
    }

    Rectangle {
        anchors.centerIn: name
        visible: card.selected
        width: name.width + 12
        height: name.height + 2
        radius: height / 2
        color: card.window.accentColor
    }
    Text {
        id: name
        anchors { horizontalCenter: parent.horizontalCenter; top: picture.bottom; topMargin: 9 }
        width: Math.min(implicitWidth, parent.width - 16)
        elide: Text.ElideRight
        text: card.setup.title
        color: card.selected ? card.window.accentTextColor : card.window.textColor
        font.family: card.window.fontFamily
        font.pixelSize: card.window.smallFontSize + 1
    }
    Text {
        anchors { horizontalCenter: parent.horizontalCenter; top: name.bottom; topMargin: 3 }
        width: Math.min(implicitWidth, parent.width - 8)
        elide: Text.ElideRight
        text: card.note
        color: card.window.secondaryColor
        font.family: card.window.fontFamily
        font.pixelSize: card.window.smallFontSize - 1
    }

    MouseArea {
        anchors.fill: parent
        onClicked: card.clicked()
        onDoubleClicked: card.doubleClicked()
    }
}
