// A small picture of a setup's desktop, drawn from its theme (setups.py,
// preview()) and its features. As high as five eighths of its width.

import QtQuick
import "../../../shell" as Shell
import "../../../shell/ThemeValues.js" as ThemeValues

Item {
    id: shot

    required property var setup
    readonly property var look: setup.preview
    // As it came, without what the user changed.
    property bool original: false
    function chosen(feature) {
        const held = setup.features.find(one => one.name === feature)
        return (original ? held?.original : held?.chosen) ?? ""
    }

    height: Math.round(width * 5 / 8)
    clip: true

    // The desktop, drawn at 640 by 400 and shown smaller.
    Item {
        id: desktop
        width: 640
        height: 400
        scale: shot.width / width
        transformOrigin: Item.TopLeft

        Image {
            id: wallpaper
            readonly property string file: shot.look.background.image ?? ""
            anchors.fill: parent
            visible: file !== ""
            source: file === "" ? "" : "file://" + (file.startsWith("/") ? "" : shot.look.theme_directory + "/") + file
            sourceSize.width: 640
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
        }
        Shell.Fill {
            anchors.fill: parent
            visible: !wallpaper.visible
            fill: wallpaper.visible ? ({}) : shot.look.background
            themeDirectory: shot.look.theme_directory
        }

        // A window.
        Rectangle {
            x: 90
            y: 80
            width: 300
            height: 190
            radius: 5
            color: ThemeValues.color(shot.look.window)
            border.color: "#60000000"
            border.width: 2
            Shell.Fill {
                x: 2
                y: 2
                width: parent.width - 4
                height: 28
                fill: shot.look.title_bar
                themeDirectory: shot.look.theme_directory
                Row {
                    spacing: 6
                    anchors.verticalCenter: parent.verticalCenter
                    x: shot.look.buttons_left ? 8 : parent.width - width - 8
                    Repeater {
                        model: shot.look.buttons
                        Shell.Fill {
                            required property var modelData
                            width: 20
                            height: 20
                            fill: modelData
                            themeDirectory: shot.look.theme_directory
                        }
                    }
                }
            }
        }

        // The Notification Center, when there is one.
        Rectangle {
            readonly property bool today: shot.chosen("notification_center") === "today"
            visible: !["", "off"].includes(shot.chosen("notification_center"))
            anchors.right: parent.right
            width: 140
            height: parent.height
            color: "#e02c2c30"
            Column {
                x: 12
                y: 44
                spacing: 12
                Repeater {
                    model: parent.parent.today ? 3 : 6
                    Rectangle {
                        width: 116
                        height: parent.parent.today ? 84 : 34
                        radius: 4
                        color: "#38ffffff"
                    }
                }
            }
        }

        // The menu bar.
        Shell.Fill {
            width: parent.width
            height: 22
            fill: shot.look.panel
            themeDirectory: shot.look.theme_directory
        }

        // The Dock, with one icon grown when it does that.
        Item {
            anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom }
            width: icons.width + 40
            height: 66
            Rectangle {
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                height: 36
                color: ThemeValues.color(shot.look.dock)
            }
            Row {
                id: icons
                x: 20
                anchors { bottom: parent.bottom; bottomMargin: 8 }
                spacing: 6
                Repeater {
                    // A theme without icons in colour gets plain tiles.
                    model: shot.look.icons.length > 0 ? shot.look.icons : ["", "", "", "", "", ""]
                    Image {
                        required property int index
                        required property string modelData
                        readonly property bool grown: index === 3 && shot.chosen("dock_magnification") === "on"
                        anchors.bottom: parent.bottom
                        width: grown ? 78 : 50
                        height: width
                        source: modelData !== "" ? "file://" + modelData : ""
                        sourceSize: Qt.size(64, 64)
                        mipmap: true
                        Rectangle {
                            anchors { fill: parent; margins: 4 }
                            visible: parent.modelData === ""
                            radius: 6
                            color: "#90ffffff"
                        }
                    }
                }
            }
        }
    }
    Rectangle {
        anchors.fill: parent
        color: "transparent"
        border.width: 1
        border.color: "#50000000"
    }
}
