// A setup in the gallery: a small picture of its desktop, drawn from its
// theme (setups.py, preview()) and its features, and its name.

import QtQuick
import "../../../shell" as Shell
import "../../../shell/ThemeValues.js" as ThemeValues

Item {
    id: card

    required property var setup
    required property var window
    property bool selected: false
    property bool inUse: false
    signal clicked()
    signal doubleClicked()

    readonly property var look: setup.preview
    function chosen(feature) {
        return setup.features.find(one => one.name === feature)?.chosen ?? ""
    }

    width: 190
    height: 158

    Rectangle {
        anchors.fill: picture
        anchors.margins: -4
        radius: 8
        color: "transparent"
        border.width: 3
        border.color: card.window.accentColor
        visible: card.selected
    }

    Item {
        id: picture
        x: 5
        y: 5
        width: 180
        height: 112
        clip: true

        Image {
            id: wallpaper
            readonly property string file: card.look.background.image ?? ""
            anchors.fill: parent
            visible: file !== ""
            source: file === "" ? "" : "file://" + (file.startsWith("/") ? "" : card.look.theme_directory + "/") + file
            sourceSize.width: 480
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
        }
        Shell.Fill {
            anchors.fill: parent
            visible: !wallpaper.visible
            fill: wallpaper.visible ? ({}) : card.look.background
            themeDirectory: card.look.theme_directory
        }

        // A window.
        Rectangle {
            x: 26
            y: 26
            width: 84
            height: 52
            radius: 3
            color: ThemeValues.color(card.look.window)
            border.color: "#50000000"
            border.width: 1
            Rectangle {
                width: parent.width
                height: 9
                radius: 3
                color: "#30808080"
                Row {
                    spacing: 2
                    anchors.verticalCenter: parent.verticalCenter
                    x: card.look.buttons_left ? 4 : parent.width - width - 4
                    Repeater {
                        model: 3
                        Rectangle { width: 4; height: 4; radius: 2; color: "#90808080" }
                    }
                }
            }
        }

        // The Notification Center, when there is one.
        Rectangle {
            visible: !["", "off"].includes(card.chosen("notification_center"))
            anchors.right: parent.right
            y: 8
            width: 38
            height: parent.height - y
            color: "#c0303034"
            Column {
                x: 4
                y: 5
                spacing: 4
                Repeater {
                    model: card.chosen("notification_center") === "today" ? 3 : 5
                    Rectangle {
                        width: 30
                        height: card.chosen("notification_center") === "today" ? 22 : 9
                        radius: 2
                        color: "#40ffffff"
                    }
                }
            }
        }

        // The menu bar.
        Shell.Fill {
            width: parent.width
            height: 8
            fill: card.look.panel
            themeDirectory: card.look.theme_directory
        }
        // The Dock, with one icon grown when it does that.
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            width: icons.width + 10
            height: 12
            color: "#70ffffff"
            Row {
                id: icons
                x: 5
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 2
                spacing: 3
                Repeater {
                    model: 7
                    Rectangle {
                        required property int index
                        readonly property bool grown: index === 3 && card.chosen("dock_magnification") === "on"
                        anchors.bottom: parent.bottom
                        width: grown ? 14 : 8
                        height: width
                        radius: 2
                        color: ["#4a90d9", "#e0793c", "#5bb85b", "#c94f7c", "#8e6fc9", "#d9b13b", "#4fb8b8"][index]
                    }
                }
            }
        }
    }

    Rectangle {
        visible: card.inUse
        x: 11
        y: 18
        width: useLabel.width + 12
        height: 16
        radius: 8
        color: card.window.accentColor
        Text {
            id: useLabel
            anchors.centerIn: parent
            text: card.window.word("in_use", "In use")
            color: card.window.accentTextColor
            font.family: card.window.fontFamily
            font.pixelSize: 10
        }
    }

    Text {
        y: 124
        width: parent.width
        horizontalAlignment: Text.AlignHCenter
        elide: Text.ElideRight
        text: card.setup.title
        color: card.window.textColor
        font.family: card.window.fontFamily
        font.pixelSize: 13
        font.bold: card.selected
    }
    Text {
        visible: card.setup.changed
        y: 141
        width: parent.width
        horizontalAlignment: Text.AlignHCenter
        text: card.window.word("changed", "Changed by you")
        color: card.window.secondaryColor
        font.family: card.window.fontFamily
        font.pixelSize: 10
    }

    MouseArea {
        anchors.fill: parent
        onClicked: card.clicked()
        onDoubleClicked: card.doubleClicked()
    }
}
