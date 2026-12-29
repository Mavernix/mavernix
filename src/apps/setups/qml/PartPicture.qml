// A small picture of one part of the look as a theme has it (setups.py,
// part_look()), for the Parts page.

import QtQuick
import QtQuick.Shapes
import "../../../shell" as Shell
import "../../../shell/ThemeValues.js" as ThemeValues

Item {
    id: picture

    // The part's name.
    required property string kind
    required property var look
    // The setup's own preview (setups.py, preview()).
    required property var preview

    clip: true

    Loader {
        anchors.fill: parent
        sourceComponent: ({ window_buttons: buttons, dock: dock, menu_bar: menuBar, menus: menus })[picture.kind] ?? null
    }

    // The setup's own title bar, with that theme's buttons.
    Component {
        id: buttons
        Item {
            Shell.Fill {
                anchors.fill: parent
                fill: picture.preview.title_bar ?? ({})
                themeDirectory: picture.preview.theme_directory ?? ""
            }
            Row {
                anchors.centerIn: parent
                spacing: picture.look.spacing ?? 4
                Repeater {
                    model: picture.look.fills ?? []
                    Shell.Fill {
                        required property var modelData
                        width: picture.look.size[0]
                        height: picture.look.size[1]
                        fill: modelData
                        themeDirectory: picture.look.theme_directory
                    }
                }
            }
        }
    }

    // The shelf with the setup's own icons, over something for it to show on.
    Component {
        id: dock
        Rectangle {
            id: ground
            readonly property color shelfColor: ThemeValues.color(picture.look.color ?? "#00000000")
            color: "#5f7f9f"
            Shape {
                visible: picture.look.slab ?? false
                x: 8
                y: 16
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    strokeWidth: -1
                    fillColor: ground.shelfColor
                    startX: 9
                    startY: 0
                    PathLine { x: ground.width - 25; y: 0 }
                    PathLine { x: ground.width - 16; y: 18 }
                    PathLine { x: 0; y: 18 }
                }
            }
            Rectangle {
                visible: !(picture.look.slab ?? false)
                x: 8
                y: 6
                width: parent.width - 16
                height: 28
                topLeftRadius: picture.look.radius ?? 0
                topRightRadius: topLeftRadius
                color: ground.shelfColor
            }
            Row {
                anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 6 }
                spacing: 3
                Repeater {
                    model: (picture.preview.icons ?? []).slice(0, 5)
                    Image {
                        required property string modelData
                        width: 18
                        height: 18
                        source: "file://" + modelData
                        sourceSize: Qt.size(36, 36)
                        mipmap: true
                    }
                }
            }
        }
    }

    Component {
        id: menuBar
        Item {
            Shell.Fill {
                anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter }
                height: 22
                fill: picture.look.background ?? ({})
                themeDirectory: picture.look.theme_directory
                // Words of a menu bar, as lines: they say nothing to read.
                Row {
                    x: 10
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8
                    Repeater {
                        model: [22, 14, 16, 18]
                        Rectangle {
                            required property int modelData
                            width: modelData
                            height: 3
                            color: ThemeValues.color(picture.look.text_color ?? "#000000")
                        }
                    }
                }
            }
        }
    }

    Component {
        id: menus
        Rectangle {
            color: "#5f7f9f"
            Rectangle {
                anchors.centerIn: parent
                width: 84
                height: 32
                radius: picture.look.radius ?? 0
                color: ThemeValues.color(picture.look.color ?? "#ffffff")
                Shell.Fill {
                    y: 11
                    width: parent.width
                    height: 10
                    fill: picture.look.highlight ?? ({})
                    themeDirectory: picture.look.theme_directory
                }
                Repeater {
                    model: [40, 52, 34]
                    Rectangle {
                        required property int index
                        required property int modelData
                        x: 10
                        y: 5 + index * 10
                        width: modelData
                        height: 2
                        color: ThemeValues.color((index === 1 ? picture.look.highlight_text_color
                                                              : picture.look.text_color) ?? "#000000")
                    }
                }
            }
        }
    }
}
