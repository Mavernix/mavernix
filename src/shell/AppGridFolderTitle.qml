// The name of an open folder in the application host. A click lets you
// change it; Return keeps it, Escape does not.

import QtQuick
import "ThemeValues.js" as ThemeValues

Item {
    id: title

    required property var host
    required property var folder
    property int size: 20
    property bool centered: false

    Rectangle {
        visible: field.activeFocus
        anchors { fill: field; margins: -6 }
        radius: 5
        color: "#30ffffff"
    }
    TextInput {
        id: field
        readonly property string name: title.folder?.name ?? ""
        onNameChanged: text = name
        Component.onCompleted: text = name
        anchors.verticalCenter: parent.verticalCenter
        x: title.centered ? Math.round((title.width - width) / 2) : 0
        width: Math.min(title.width, Math.max(implicitWidth + 4, 40))
        clip: true
        color: ThemeValues.color(title.host.looks.label_color ?? "#ffffff")
        font.family: title.host.theme.fonts.interface.family
        font.pixelSize: title.size
        selectByMouse: true
        maximumLength: 60
        onActiveFocusChanged: {
            if (activeFocus) {
                selectAll()
            } else {
                title.host.renameFolder(title.folder?.id ?? "", text)
                text = Qt.binding(() => field.name)
            }
        }
        Keys.onReturnPressed: title.host.takeKeyboard()
        Keys.onEnterPressed: title.host.takeKeyboard()
        Keys.onEscapePressed: {
            text = name
            title.host.takeKeyboard()
        }
    }
}
