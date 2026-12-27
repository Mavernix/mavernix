// A question that slides out from under the title bar and holds the window
// until it is answered. Its looks are the theme's [dialog].

import QtQuick
import "../../../shell" as Shell
import "../../../shell/ThemeValues.js" as ThemeValues

Item {
    id: sheet

    required property var window
    // Whether it shows; what is said, and the button that does it.
    property bool open: false
    property string title: ""
    property string text: ""
    property string action: ""
    // For a question that takes a name.
    property bool wantsName: false
    property string placeholder: ""
    readonly property string name: field.text.trim()
    property alias nameText: field.text
    // What a sheet shows beside its texts, between them and the name.
    default property alias content: extra.data
    property int boxWidth: 420
    // Off for one that only tells something.
    property bool asks: true
    signal accepted()
    signal refused()

    readonly property var looks: window.buttonLooks
    property bool answerable: !wantsName || name !== ""

    anchors.fill: parent
    visible: open || box.y > -box.height
    clip: true

    onOpenChanged: {
        if (open) {
            field.text = ""
            // Once it is visible: a hidden item takes no keys.
            Qt.callLater(takeKeys)
        }
    }
    function takeKeys() {
        if (wantsName) {
            field.input.forceActiveFocus()
        } else {
            keys.forceActiveFocus()
        }
    }

    function accept() {
        if (open && answerable) {
            accepted()
        }
    }

    Item {
        id: keys
        Keys.onReturnPressed: sheet.accept()
        Keys.onEnterPressed: sheet.accept()
    }
    Keys.onEscapePressed: sheet.refused()

    // The window behind takes no clicks meanwhile.
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        onWheel: wheel => wheel.accepted = true
    }

    Repeater {
        // A soft edge around it.
        model: 5
        Rectangle {
            required property int index
            anchors { fill: box; margins: -index - 1 }
            color: "transparent"
            border.width: 1
            border.color: Qt.rgba(0, 0, 0, 0.16 - index * 0.03)
        }
    }
    Rectangle {
        id: box
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.max(sheet.boxWidth, buttons.width + 40)
        height: column.height + 36
        y: sheet.open ? 0 : -height
        color: ThemeValues.color(sheet.looks.background)
        Behavior on y {
            NumberAnimation { duration: 180; easing.type: Easing.InOutQuad }
        }

        Column {
            id: column
            x: 20
            y: 20
            width: parent.width - 40
            spacing: 10

            Text {
                width: parent.width
                wrapMode: Text.Wrap
                text: sheet.title
                color: sheet.window.textColor
                font.family: sheet.window.fontFamily
                font.pixelSize: sheet.window.fontSize
                font.bold: true
            }
            Text {
                visible: text !== ""
                width: parent.width
                wrapMode: Text.Wrap
                text: sheet.text
                color: sheet.window.textColor
                font.family: sheet.window.fontFamily
                font.pixelSize: sheet.window.smallFontSize
            }
            Column {
                id: extra
                visible: children.length > 0
                width: parent.width
            }
            TextField {
                id: field
                visible: sheet.wantsName
                window: sheet.window
                width: parent.width
                placeholder: sheet.placeholder
                onAccepted: sheet.accept()
            }
            Row {
                id: buttons
                anchors.right: parent.right
                spacing: sheet.window.buttonGap
                ThemedButton {
                    visible: sheet.asks
                    window: sheet.window
                    text: sheet.window.word("cancel", "Cancel")
                    onClicked: sheet.refused()
                }
                ThemedButton {
                    window: sheet.window
                    isDefault: true
                    enabled: sheet.answerable
                    text: sheet.action
                    onClicked: sheet.accept()
                }
            }
        }
    }
}
