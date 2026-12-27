// A button that shows which choice holds, and opens the others as a menu
// over itself (Main.qml's menuLayer).

import QtQuick

Item {
    id: button

    // [{ name, title }], and the name of the one that holds.
    required property var choices
    required property string chosen
    required property var window
    // Shown when none of them holds.
    property string otherwise: ""
    signal picked(string name)

    readonly property var look: window.controls.popup_button
    readonly property int index: choices.findIndex(one => one.name === chosen)
    readonly property real textInset: look?.text_inset ?? 10
    // Room for the mark at the right.
    readonly property real endRoom: Math.max(18, look?.slice?.[1] ?? 0) + 4

    // As wide as its longest choice, so it stays put when that changes.
    FontMetrics {
        id: metrics
        font: label.font
    }
    implicitWidth: {
        let widest = 0
        for (const title of choices.map(one => one.title).concat(otherwise)) {
            widest = Math.max(widest, metrics.advanceWidth(title))
        }
        return Math.ceil(textInset + widest + endRoom)
    }
    implicitHeight: box.implicitHeight

    ControlBox {
        id: box
        anchors.fill: parent
        look: button.look
        window: button.window
        state_name: !button.enabled ? "disabled" : area.pressed ? "pressed" : "normal"
    }
    Text {
        id: label
        x: button.textInset
        y: box.labelMiddle - height / 2
        width: parent.width - x - button.endRoom
        elide: Text.ElideRight
        text: button.index >= 0 ? button.choices[button.index].title : button.otherwise
        color: button.window.textColor
        opacity: button.enabled ? 1 : 0.5
        font.family: button.window.fontFamily
        font.pixelSize: button.window.fontSize
    }
    Text {
        visible: !(button.look?.includes_arrows ?? false)
        anchors { right: parent.right; rightMargin: 7; verticalCenter: parent.verticalCenter }
        text: "▾"
        color: button.window.textColor
        font.pixelSize: button.window.fontSize
    }
    MouseArea {
        id: area
        anchors.fill: parent
        onPressed: button.window.openMenu(button)
    }
}
