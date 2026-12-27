// The notifications Banners.qml keeps, grouped by program under a heading, or
// a line saying there are none: what every variant of the Notification Center
// has in common. Theme: [notifications.list]; wording: the config's
// [notifications]. With `cards`, each program's stand on a card of their own.

import QtQuick
import Quickshell
import "ThemeValues.js" as ThemeValues

Item {
    id: list

    IconSource {
        id: themeIcons
    }

    required property var settings
    required property var banners
    property bool cards: false
    // Has a Do Not Disturb switch above the list, out of sight until the list
    // is scrolled down to it, as on OS X 10.8; in sight while it is on.
    property bool quietSwitch: false
    function tuckAway() {
        flickable.contentY = quietSwitch && !banners.doNotDisturb ? quietRow.height : 0
    }
    property color cardColor: "transparent"
    property color cardBorderColor: "transparent"

    readonly property var theme: settings.theme
    readonly property var looks: (theme.notifications ?? ({})).list ?? ({})
    readonly property var words: settings.config.notifications ?? ({})
    readonly property string themeDirectory: settings.theme_directory

    // [{ name, icon, notifications }], one per program.
    readonly property var sections: {
        const byProgram = []
        for (const notification of banners.kept) {
            let section = byProgram.find(other => other.name === notification.appName)
            if (section === undefined) {
                section = { name: notification.appName, icon: notification.appIcon, notifications: [] }
                byProgram.push(section)
            }
            section.notifications.push(notification)
        }
        return byProgram
    }

    function ago(moment, now) {
        const minutes = Math.floor((now - moment) / 60000)
        if (minutes < 1) {
            return words.time_now ?? "now"
        }
        if (minutes < 60) {
            return (words.time_minutes ?? "%1m ago").arg(minutes)
        }
        return (words.time_hours ?? "%1h ago").arg(Math.floor(minutes / 60))
    }
    SystemClock {
        id: clock
        precision: SystemClock.Minutes
    }

    component ListText: Text {
        color: ThemeValues.color(list.looks.text_color ?? "#ffffff")
        font.family: list.theme.fonts.notification_list.family
        font.pixelSize: list.theme.fonts.notification_list.size
        elide: Text.ElideRight
    }

    ListText {
        visible: list.sections.length === 0
        anchors.horizontalCenter: parent.horizontalCenter
        y: (list.looks.empty_text_top ?? 280)
        text: list.words.none_label ?? "No notifications"
        font.bold: true
    }

    Flickable {
        id: flickable
        anchors.fill: parent
        // A short list too can be scrolled as far as the switch is high.
        contentHeight: Math.max(quietRow.height + column.height, height + quietRow.height)
        clip: true
        Component.onCompleted: list.tuckAway()

        TrackpadScroll {}

        Item {
            id: quietRow
            visible: list.quietSwitch
            width: parent.width
            height: visible ? 40 : 0

            ListText {
                x: list.looks.text_left ?? 30
                anchors.verticalCenter: parent.verticalCenter
                text: list.words.do_not_disturb_label ?? "Do Not Disturb"
                font.bold: true
            }
            Rectangle {
                id: quiet
                readonly property bool on: list.banners.doNotDisturb
                anchors.right: parent.right
                anchors.rightMargin: list.looks.time_right ?? 10
                anchors.verticalCenter: parent.verticalCenter
                width: 46
                height: 20
                radius: height / 2
                color: on ? ThemeValues.color(list.theme.panel.title_highlight?.color ?? "#3b7ded") : "#40000000"
                border.color: "#50000000"
                Rectangle {
                    x: quiet.on ? parent.width - width - 1 : 1
                    y: 1
                    width: 18
                    height: 18
                    radius: height / 2
                    border.color: "#60000000"
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#fdfdfd" }
                        GradientStop { position: 1; color: "#d2d2d2" }
                    }
                    Behavior on x {
                        NumberAnimation { duration: 140; easing.type: Easing.OutCubic }
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: list.banners.doNotDisturb = !list.banners.doNotDisturb
                }
            }
        }

        Column {
            id: column
            y: quietRow.height
            visible: list.sections.length > 0
            width: parent.width
            spacing: list.cards ? 10 : 0

            Item {
                width: parent.width
                height: list.looks.heading_height ?? 22
                ListText {
                    x: list.looks.text_left ?? 30
                    anchors.verticalCenter: parent.verticalCenter
                    text: list.words.list_title ?? "Notifications"
                    color: ThemeValues.color(list.looks.heading_color ?? list.looks.text_color ?? "#ffffff")
                    font.pixelSize: list.theme.fonts.notification_list_heading.size
                    font.bold: list.theme.fonts.notification_list_heading.bold ?? true
                }
                // Takes every notification away at once.
                ListText {
                    anchors.right: parent.right
                    anchors.rightMargin: list.looks.time_right ?? 10
                    anchors.verticalCenter: parent.verticalCenter
                    text: list.words.clear_all_label ?? "Clear All"
                    color: ThemeValues.color(list.looks.heading_color ?? list.looks.text_color ?? "#ffffff")
                    opacity: clearAll.pressed ? 0.5 : (clearAll.containsMouse ? 1 : 0.8)
                    font.underline: clearAll.containsMouse
                    MouseArea {
                        id: clearAll
                        anchors.fill: parent
                        anchors.margins: -4
                        hoverEnabled: true
                        onClicked: list.banners.dismissAll()
                    }
                }
            }

            Repeater {
                model: list.sections

                Rectangle {
                    id: card
                    required property var modelData
                    x: list.cards ? 12 : 0
                    width: column.width - 2 * x
                    height: section.height
                    radius: list.cards ? 10 : 0
                    color: list.cards ? list.cardColor : "transparent"
                    border.color: list.cardBorderColor
                    border.width: list.cards ? 1 : 0

                    Column {
                        id: section
                        readonly property var modelData: card.modelData
                        width: parent.width

                        Item {
                            width: parent.width
                            height: list.looks.section_height ?? 24
                            Fill {
                                visible: !list.cards
                                anchors.fill: parent
                                fill: list.looks.section_background ?? ({ color: "#00000040" })
                                themeDirectory: list.themeDirectory
                            }
                            Image {
                                x: list.looks.icon_left ?? 10
                                anchors.verticalCenter: parent.verticalCenter
                                width: 16
                                height: 16
                                sourceSize: Qt.size(16, 16)
                                source: section.modelData.icon !== "" ? themeIcons.find(section.modelData.icon) : ""
                            }
                            ListText {
                                x: list.looks.text_left ?? 30
                                width: parent.width - x - 40
                                anchors.verticalCenter: parent.verticalCenter
                                text: section.modelData.name
                                font.pixelSize: list.theme.fonts.notification_list_heading.size
                                font.bold: list.theme.fonts.notification_list_heading.bold ?? true
                            }
                            Item {
                                id: closeButton
                                readonly property var picture: list.looks.close_image
                                width: 24
                                height: parent.height
                                x: parent.width - width - (list.looks.close_right ?? 6)
                                Image {
                                    visible: closeButton.picture !== undefined
                                    anchors.centerIn: parent
                                    source: closeButton.picture !== undefined
                                        ? "file://" + list.themeDirectory + "/"
                                          + (closeArea.pressed ? (list.looks.close_pressed_image ?? closeButton.picture)
                                                               : closeButton.picture)
                                        : ""
                                }
                                ListText {
                                    visible: closeButton.picture === undefined
                                    anchors.centerIn: parent
                                    text: "×"
                                    opacity: closeArea.pressed ? 0.5 : 1
                                }
                                MouseArea {
                                    id: closeArea
                                    anchors.fill: parent
                                    onClicked: list.banners.dismissProgram(section.modelData.name)
                                }
                            }
                        }

                        Repeater {
                            model: section.modelData.notifications

                            Item {
                                id: entry
                                required property var modelData
                                required property int index
                                width: section.width
                                height: body.y + (body.text !== "" ? body.height : 0)
                                        + (list.looks.entry_bottom_padding ?? 6)

                                Rectangle {
                                    visible: list.looks.divider_color !== undefined && !(list.cards && entry.index === section.modelData.notifications.length - 1)
                                    anchors.bottom: parent.bottom
                                    width: parent.width
                                    height: 1
                                    color: ThemeValues.color(list.looks.divider_color)
                                }
                                Image {
                                    visible: list.looks.unread_image !== undefined
                                    x: list.looks.unread_left ?? 12
                                    y: list.looks.unread_top ?? 8
                                    source: visible ? "file://" + list.themeDirectory + "/" + list.looks.unread_image : ""
                                }
                                ListText {
                                    id: title
                                    x: list.looks.text_left ?? 30
                                    y: list.looks.title_top ?? 2
                                    width: parent.width - x - 60
                                    text: entry.modelData.summary
                                    font.bold: true
                                }
                                ListText {
                                    // Under the pointer, the time gives way to a close button.
                                    visible: !entryHover.hovered
                                    anchors.right: parent.right
                                    anchors.rightMargin: list.looks.time_right ?? 10
                                    y: (list.looks.title_top ?? 2) + 3
                                    text: list.ago(list.banners.arrivedAt(entry.modelData), clock.date.getTime())
                                    font.pixelSize: list.theme.fonts.notification_list_time.size
                                    font.bold: list.theme.fonts.notification_list_time.bold ?? true
                                }
                                ListText {
                                    id: body
                                    x: title.x
                                    y: title.y + (list.looks.line_height ?? 17)
                                    width: parent.width - x - (list.looks.time_right ?? 10)
                                    text: entry.modelData.body
                                    wrapMode: Text.WordWrap
                                    maximumLineCount: 3
                                    lineHeightMode: Text.FixedHeight
                                    lineHeight: list.looks.line_height ?? 17
                                }
                                HoverHandler {
                                    id: entryHover
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: list.banners.answerKept(entry.modelData)
                                }
                                ListText {
                                    visible: entryHover.hovered
                                    anchors.right: parent.right
                                    anchors.rightMargin: list.looks.time_right ?? 10
                                    y: list.looks.title_top ?? 2
                                    text: "×"
                                    font.bold: true
                                    opacity: entryClose.pressed ? 0.5 : 1
                                    MouseArea {
                                        id: entryClose
                                        anchors.fill: parent
                                        anchors.margins: -6
                                        onClicked: list.banners.dismiss(entry.modelData)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
