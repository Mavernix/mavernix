// The number on a program's icon in the dock, such as its unread messages.
// It sits on the icon's upper right corner and grows with it.

import QtQuick
import "ThemeValues.js" as ThemeValues

Item {
    id: badge

    required property int count
    required property real iconSize
    // The theme's [dock.badge]; every value has a fallback.
    property var looks: ({})
    property string themeDirectory: ""
    property string fontFamily: ""

    // Drawn for a large icon and scaled: text laid out anew at every step
    // of the magnification would jump.
    readonly property real drawnFor: 128
    readonly property real side: drawnFor * (looks.share ?? 0.34)

    visible: count > 0
    width: Math.max(side, number.implicitWidth + side * 0.6)
    height: side
    transformOrigin: Item.TopRight
    scale: iconSize / drawnFor

    Fill {
        anchors.fill: parent
        fill: Object.assign({ radius: badge.side / 2 }, badge.looks.background ?? { gradient: ["#f2564b", "#cf1a12"] })
        themeDirectory: badge.themeDirectory
    }
    Rectangle {
        anchors.fill: parent
        radius: height / 2
        color: "transparent"
        border.width: badge.side * (badge.looks.border_share ?? 0.08)
        border.color: ThemeValues.color(badge.looks.border_color ?? "#ffffff")
    }
    Text {
        id: number
        anchors.centerIn: parent
        text: badge.count > 9999 ? "9999+" : badge.count
        color: ThemeValues.color(badge.looks.text_color ?? "#ffffff")
        font.family: badge.fontFamily
        font.pixelSize: badge.side * 0.6
        font.bold: true
    }
}
