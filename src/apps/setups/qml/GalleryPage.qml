// Every setup as a cover with its desktop on it: to switch to one, to change what
// one does, or to make a new one.

import QtQuick

Item {
    id: page

    required property var window
    readonly property var chosen: window.chosen

    // The covers, and a place at the right for one more.
    Rectangle {
        id: stage
        anchors { left: parent.left; right: parent.right; top: parent.top; bottom: parent.bottom; bottomMargin: 88 }
        color: "#000000"

        CoverFlow {
            id: flow
            anchors { fill: parent; rightMargin: 150 }
            window: page.window
            onOpened: page.window.edit(page.window.chosenName)
        }
        PlusCover {
            id: plus
            x: parent.width - width - 34
            y: flow.floorY - height
            width: 92
            window: page.window
            enabled: !setups.busy
            onClicked: page.window.asking = "create"
        }
        Text {
            anchors { horizontalCenter: plus.horizontalCenter; bottom: parent.bottom; bottomMargin: 51 }
            text: page.window.word("new", "New Setup")
            color: "#ffffff"
            font.family: page.window.fontFamily
            font.pixelSize: page.window.fontSize
            font.bold: true
        }
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: "#60000000"
        }
    }

    Text {
        anchors { left: parent.left; leftMargin: 20; right: appearance.left; rightMargin: 12; verticalCenter: appearance.verticalCenter }
        elide: Text.ElideRight
        text: (page.chosen?.changed ? page.window.word("with_changes", "With your changes.") + " " : "")
            + (page.chosen?.description ?? "")
        color: page.window.textColor
        font.family: page.window.fontFamily
        font.pixelSize: page.window.smallFontSize
    }
    AppearancePicker {
        id: appearance
        anchors { right: parent.right; rightMargin: 20; top: stage.bottom; topMargin: 12 }
        height: 25
        window: page.window
    }

    Row {
        anchors { left: parent.left; leftMargin: page.window.buttonMargin; bottom: parent.bottom; bottomMargin: 10 }
        spacing: page.window.buttonGap
        ThemedButton {
            window: page.window
            enabled: page.chosen !== null
            text: page.window.word("edit", "Customize…")
            onClicked: page.window.edit(page.chosen.name)
        }
        // The setup as its theme brought it, beside the one that was changed.
        ThemedButton {
            window: page.window
            visible: (page.chosen?.base ?? false) && page.chosen.changed
            enabled: !setups.busy
            text: page.window.word("original_open", "New From Original…")
            onClicked: {
                page.window.originalOf = page.chosen
                page.window.asking = "create"
            }
        }
        ThemedButton {
            window: page.window
            text: page.window.word("more", "Get More Themes…")
            onClicked: setups.openThemeInstaller()
        }
        ThemedButton {
            window: page.window
            enabled: !setups.busy
            text: page.window.word("import_open", "Import…")
            onClicked: page.window.chooseImport()
        }
    }
    UseButton {
        anchors { right: parent.right; rightMargin: page.window.buttonMargin; bottom: parent.bottom; bottomMargin: 10 }
        window: page.window
    }
}
