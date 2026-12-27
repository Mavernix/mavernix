// Every setup as a picture of its desktop: to switch to one, to change what
// one does, or to make a new one.

import QtQuick

Item {
    id: page

    required property var window
    readonly property var chosen: window.chosen

    Well {
        id: well
        window: page.window
        anchors { fill: parent; leftMargin: 20; rightMargin: 20; topMargin: 20; bottomMargin: 104 }

        GridView {
            id: grid
            readonly property int columns: Math.max(1, Math.floor((well.width - 12) / 204))
            anchors { fill: parent; leftMargin: 5; rightMargin: 5 }
            topMargin: 6
            bottomMargin: 6
            cellWidth: Math.floor(width / columns)
            cellHeight: 172
            boundsBehavior: Flickable.StopAtBounds
            // Counted, not the list itself: a change then keeps the place.
            model: setups.all.length
            delegate: Item {
                required property int index
                readonly property var setup: setups.all[index]
                width: grid.cellWidth
                height: grid.cellHeight
                SetupCard {
                    anchors.horizontalCenter: parent.horizontalCenter
                    setup: parent.setup
                    window: page.window
                    selected: parent.setup.name === page.window.chosenName
                    note: [parent.setup.name === page.window.runningSetup?.name ? page.window.word("in_use", "In Use") : "",
                           parent.setup.changed ? page.window.word("changed", "Changed") : ""].filter(one => one !== "").join(", ")
                    onClicked: page.window.chosenName = parent.setup.name
                    onDoubleClicked: page.window.edit(parent.setup.name)
                }
            }
        }
        ScrollMark {
            list: grid
            window: page.window
        }
    }

    Text {
        id: title
        anchors { left: well.left; top: well.bottom; topMargin: 12; right: appearance.left; rightMargin: 12 }
        elide: Text.ElideRight
        text: page.chosen?.title ?? ""
        color: page.window.textColor
        font.family: page.window.fontFamily
        font.pixelSize: page.window.fontSize
        font.bold: true
    }
    Text {
        anchors { left: well.left; top: title.bottom; topMargin: 3; right: appearance.left; rightMargin: 12 }
        elide: Text.ElideRight
        text: page.chosen?.description ?? ""
        color: page.window.secondaryColor
        font.family: page.window.fontFamily
        font.pixelSize: page.window.smallFontSize
    }
    AppearancePicker {
        id: appearance
        anchors { right: well.right; top: well.bottom; topMargin: 14 }
        window: page.window
    }

    Row {
        anchors { left: parent.left; leftMargin: page.window.buttonMargin; bottom: parent.bottom; bottomMargin: 10 }
        spacing: page.window.buttonGap
        ThemedButton {
            window: page.window
            enabled: !setups.busy
            text: page.window.word("new", "New Setup…")
            onClicked: page.window.asking = "create"
        }
        ThemedButton {
            window: page.window
            enabled: page.chosen !== null
            text: page.window.word("edit", "Customize…")
            onClicked: page.window.edit(page.chosen.name)
        }
        ThemedButton {
            window: page.window
            text: page.window.word("more", "Get More Themes…")
            onClicked: setups.openThemeInstaller()
        }
    }
    UseButton {
        anchors { right: parent.right; rightMargin: page.window.buttonMargin; bottom: parent.bottom; bottomMargin: 10 }
        window: page.window
    }
}
