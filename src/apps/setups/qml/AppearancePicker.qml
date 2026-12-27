// The chosen setup's light or dark look: at once if it is in use, else for
// when it will be.

import QtQuick

Row {
    id: picker

    required property var window
    property bool labelled: true

    spacing: 6
    visible: (window.chosen?.appearances.length ?? 0) > 1

    Text {
        anchors.verticalCenter: parent.verticalCenter
        visible: picker.labelled
        text: picker.window.word("appearance", "Appearance:")
        color: picker.window.textColor
        font.family: picker.window.fontFamily
        font.pixelSize: picker.window.fontSize
    }
    PopupButton {
        window: picker.window
        enabled: !setups.busy
        choices: picker.window.chosen?.appearances ?? []
        chosen: picker.window.chosen !== null ? picker.window.desktopOf(picker.window.chosen) : ""
        onPicked: name => {
            if (picker.window.chosenRuns) {
                setups.use(name)
            } else {
                picker.window.wantedAppearance = name
            }
        }
    }
}
