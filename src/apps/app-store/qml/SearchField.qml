// The search field at the toolbar's right: the theme's rounded field with
// its magnifier (search_icon) at the left. Escape empties it.

import QtQuick
import "../../../shell" as Shell

Item {
    id: field

    required property var looks
    property alias text: input.text

    width: looks.value("search_field_size")[0]
    height: looks.value("search_field_size")[1]

    Shell.Fill {
        anchors.fill: parent
        themeDirectory: field.looks.themeDirectory
        fill: field.looks.value("search_field")
    }

    // Centered magnifying glass + "Search" placeholder (hides when focused or non-empty).
    Row {
        id: placeholder
        anchors.centerIn: parent
        spacing: 5
        visible: input.text === "" && !input.activeFocus
        opacity: 0.7

        Image {
            visible: source != ""
            width: 13
            height: 13
            anchors.verticalCenter: parent.verticalCenter
            fillMode: Image.PreserveAspectFit
            source: field.looks.picture("search_icon")
        }
        Item {
            visible: field.looks.picture("search_icon") === ""
            width: 13
            height: 13
            anchors.verticalCenter: parent.verticalCenter

            Rectangle {
                x: 0.5
                y: 0.5
                width: 8.5
                height: 8.5
                radius: width / 2
                color: "transparent"
                border.width: 1.4
                border.color: field.looks.color("search_text_color")
            }
            Rectangle {
                x: 7.8
                y: 8.8
                width: 4.2
                height: 1.4
                radius: 0.7
                rotation: 45
                transformOrigin: Item.Left
                color: field.looks.color("search_text_color")
            }
        }
        StoreText {
            anchors.verticalCenter: parent.verticalCenter
            looks: field.looks
            color: field.looks.color("search_text_color")
            text: field.looks.word("search")
        }
    }

    TextInput {
        id: input
        anchors.left: parent.left
        anchors.leftMargin: 10
        anchors.right: parent.right
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        readonly property var themeFont: field.looks.font("text")
        font.family: themeFont.family
        font.pixelSize: themeFont.size
        color: field.looks.color("search_text_color")
        selectByMouse: true
        clip: true
        Keys.onEscapePressed: text = ""
    }

    MouseArea {
        anchors.fill: parent
        onClicked: input.forceActiveFocus()
    }
}
