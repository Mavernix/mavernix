// A new setup: the theme it is built on, and its name. What it does is
// picked after that, on its own page.

import QtQuick

Sheet {
    id: sheet

    // The setups the themes come with; a new one starts as they are.
    readonly property var bases: setups.all.filter(one => one.base)
    property string baseName: ""
    readonly property var base: bases.find(one => one.name === baseName) ?? bases[0] ?? null
    property alias useAtOnce: atOnce.checked
    // The name offered, until another is typed.
    readonly property string offered: base === null ? "" : window.word("new_name", "My %1").arg(base.title)
    onOfferedChanged: {
        if (open && (nameText === "" || nameText === lastOffered)) {
            nameText = offered
        }
        lastOffered = offered
    }
    property string lastOffered: ""

    boxWidth: Math.min(window.width - 60, Math.max(440, Math.min(bases.length, 3) * 170 + 42))
    wantsName: true
    title: window.word("new_question", "Which theme should it be built on?")
    text: (base !== null && base.theme_note !== "" ? base.theme_note + " " : "")
        + window.word("new_text", "The setup starts as this theme comes; then you pick each of its features.")
    action: window.word("create", "Create")

    onOpenChanged: {
        if (open) {
            const running = window.runningSetup
            baseName = running?.base ? running.name : bases[0]?.name ?? ""
            atOnce.checked = true
            nameText = offered
            lastOffered = offered
        }
    }

    Well {
        width: parent.width
        height: 146
        window: sheet.window
        ListView {
            id: list
            anchors { fill: parent; leftMargin: 4; rightMargin: 4 }
            orientation: ListView.Horizontal
            boundsBehavior: Flickable.StopAtBounds
            model: sheet.bases.length
            delegate: SetupCard {
                required property int index
                setup: sheet.bases[index]
                window: sheet.window
                pictureWidth: 136
                selected: setup.name === sheet.base?.name
                original: true
                onClicked: sheet.baseName = setup.name
                onDoubleClicked: sheet.accept()
            }
        }
    }
    Item {
        width: 1
        height: 8
    }
    CheckBox {
        id: atOnce
        window: sheet.window
        text: sheet.window.word("use_at_once", "Use it right away, so every change shows")
        onClicked: checked = !checked
    }
}
