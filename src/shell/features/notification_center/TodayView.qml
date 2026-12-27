// The Notification Center's "today" variant: a panel that slides in over the
// desktop, with two pages, Today (TodayWidgets.qml) and Notifications. A press
// beside it or Escape closes it. Theme: [notifications.list], its colours for
// everything here, and [animation.notification_list]; a theme whose list
// pushes the desktop aside lends its time and curve, and this still slides.
//
// From Darwinism (github.com/Davit-2100/Darwinism, NotificationList.qml).

import QtQuick
import Quickshell
import Quickshell.Wayland
import qs
import "../../ThemeValues.js" as ThemeValues

PanelWindow {
    id: list

    required property var settings
    required property var banners
    required property var choices

    readonly property var theme: settings.theme
    readonly property var looks: (theme.notifications ?? ({})).list ?? ({})
    readonly property string themeDirectory: settings.theme_directory
    readonly property var motion: (theme.animation ?? ({})).notification_list ?? ({ kind: "none" })

    // Light text means a dark panel, whatever the theme is called.
    readonly property color textColor: ThemeValues.color(looks.text_color ?? "#ffffff")
    readonly property bool isDark: textColor.hslLightness > 0.5
    readonly property bool cards: true
    readonly property color cardColor: isDark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(1, 1, 1, 0.78)
    readonly property color cardBorderColor: Qt.alpha(textColor, 0.1)
    readonly property real panelWidth: Math.max(looks.width ?? 320, 360)

    property string page: "today"
    readonly property var pages: [
        { id: "today", label: settings.config.notifications?.today_title ?? "Today" },
        { id: "notifications", label: settings.config.notifications?.list_title ?? "Notifications" }
    ]

    property bool open: false
    function toggle() {
        open = !open
    }
    property real shown: open ? 1 : 0
    Behavior on shown {
        NumberAnimation {
            duration: list.motion.kind === "none" ? 0 : (list.motion.duration_ms ?? 200)
            easing.type: ThemeValues.easing(list.motion.curve)
        }
    }
    readonly property bool showing: shown > 0

    // The switch is only here: without this variant nobody could turn it off.
    Component.onDestruction: banners.doNotDisturb = false

    visible: showing && keepShown.canShow
    KeepShown {
        id: keepShown
        target: list
    }

    // The whole screen below the menu bar, so that a press beside it closes it.
    anchors {
        top: true
        bottom: true
        left: true
        right: true
    }
    margins.top: theme.panel?.height ?? 0
    exclusionMode: ExclusionMode.Ignore
    WlrLayershell.namespace: "desktop-notifications"
    property var fullScreen: null
    WlrLayershell.layer: fullScreen?.active ? WlrLayer.Overlay : WlrLayer.Top
    WlrLayershell.keyboardFocus: open ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None
    color: "transparent"
    mask: Region {
        item: list.open ? everything : slab
    }

    Item {
        id: everything
        anchors.fill: parent
        focus: true
        Keys.onEscapePressed: list.open = false
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onPressed: list.open = false
        }
    }

    Item {
        id: slab
        x: parent.width - Math.round(list.shown * width)
        width: list.panelWidth
        height: parent.height

        // A press between the parts is not one beside the panel.
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
        }

        Fill {
            anchors.fill: parent
            fill: list.looks.background ?? ({ color: "#303030" })
            themeDirectory: list.themeDirectory
        }

        Item {
            id: header
            width: parent.width
            height: 48

            Rectangle {
                anchors.centerIn: parent
                width: parent.width - 36
                height: 26
                radius: 6
                color: Qt.alpha(list.textColor, 0.1)
                border.color: Qt.alpha(list.textColor, 0.12)
                border.width: 1

                Row {
                    anchors.fill: parent
                    anchors.margins: 2

                    Repeater {
                        model: list.pages

                        Rectangle {
                            id: tab
                            required property var modelData
                            readonly property bool selected: list.page === modelData.id
                            width: parent.width / 2
                            height: parent.height
                            radius: 5
                            color: !selected ? "transparent"
                                : list.isDark ? Qt.rgba(1, 1, 1, 0.24) : Qt.rgba(1, 1, 1, 0.92)

                            Text {
                                anchors.centerIn: parent
                                text: tab.modelData.label
                                color: Qt.alpha(list.textColor, tab.selected ? 1 : 0.75)
                                font.family: list.theme.fonts.notification_list.family
                                font.pixelSize: 12
                                font.weight: tab.selected ? Font.Medium : Font.Normal
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: list.page = tab.modelData.id
                            }
                        }
                    }
                }
            }

            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: 1
                color: Qt.alpha(list.textColor, 0.11)
            }
        }

        Item {
            anchors { top: header.bottom; bottom: parent.bottom; left: parent.left; right: parent.right }

            TodayWidgets {
                anchors.fill: parent
                visible: list.page === "today"
                list: list
                banners: list.banners
                choices: list.choices
                isDark: list.isDark
            }
            NotificationEntries {
                anchors.fill: parent
                anchors.topMargin: 6
                visible: list.page === "notifications"
                settings: list.settings
                banners: list.banners
                cards: list.cards
                cardColor: list.cardColor
                cardBorderColor: list.cardBorderColor
            }
        }
    }
}
