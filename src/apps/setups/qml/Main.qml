// The Setups window: the gallery at the top, and under it the chosen setup
// with its features and its words. A choice is written at once, also for a
// setup that is not in use. `settings` and `setups` come from main.cpp.

import QtQuick
import QtQuick.Window
import "../../../shell" as Shell
import "../../../shell/ThemeValues.js" as ThemeValues

Window {
    id: root

    // The theme's own values where it has them: the App Store's window, the
    // shell's buttons and its highlighted menu entry.
    readonly property var looks: settings.theme.app_store ?? ({})
    readonly property var buttonLooks: settings.theme.dialog
    readonly property var fonts: settings.theme.fonts
    readonly property string themeDirectory: settings.theme_directory
    readonly property string fontFamily: fonts.interface.family
    readonly property color textColor: ThemeValues.color(looks.text_color ?? "#202020")
    readonly property color secondaryColor: ThemeValues.color(looks.secondary_text_color ?? "#707070")
    readonly property color accentColor: ThemeValues.color(settings.theme.controls?.highlight_color ?? "#3a6ea5")
    readonly property color accentTextColor: ThemeValues.color(settings.theme.controls?.highlight_text_color ?? "#ffffff")
    readonly property color fieldColor: Qt.alpha(textColor, 0.04)

    readonly property var words: (settings.config.setups ?? ({})).words ?? ({})
    function word(key, fallback) {
        return words[key] ?? fallback
    }

    property string chosenName: ""
    readonly property var chosen: setups.all.find(one => one.name === chosenName) ?? null
    readonly property var runningSetup:
        setups.all.find(one => one.appearances.some(appearance => appearance.name === setups.running)) ?? null
    property string page: "features"
    // "copy", "reset" or "remove" while its question shows.
    property string asking: ""

    title: (settings.config.setups ?? ({})).name ?? "Setups"
    width: 900
    height: 660
    minimumWidth: 780
    minimumHeight: 520
    visible: true
    color: ThemeValues.color(looks.background ?? "#ffffff")

    Connections {
        target: setups
        function onChanged() {
            if (root.chosen === null) {
                root.chosenName = (root.runningSetup ?? setups.all[0])?.name ?? ""
            }
        }
        function onCreated(name) {
            root.chosenName = name
            gallery.positionViewAtEnd()
        }
    }

    component Label: Text {
        color: root.textColor
        font.family: root.fontFamily
        font.pixelSize: 12
    }
    component Button: Shell.PushButton {
        looks: root.buttonLooks
        fonts: root.fonts
        themeDirectory: root.themeDirectory
        width: wantedWidth
        opacity: enabled || isDefault ? 1 : 0.45
    }

    ListView {
        id: gallery
        x: 16
        y: 14
        width: parent.width - 32
        height: 162
        orientation: ListView.Horizontal
        spacing: 8
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: setups.all
        delegate: SetupCard {
            required property var modelData
            setup: modelData
            window: root
            selected: modelData.name === root.chosenName
            inUse: modelData.name === root.runningSetup?.name
            onClicked: root.chosenName = modelData.name
            onDoubleClicked: setups.use(root.desktopOf(modelData))
        }
        footer: Item {
            width: 170
            height: 158
            Button {
                x: 12
                y: 48
                text: root.word("more", "Get More Themes…")
                onClicked: setups.openThemeInstaller()
            }
        }
        // A wheel turns the gallery sideways.
        WheelHandler {
            onWheel: event => {
                const step = event.angleDelta.y !== 0 ? event.angleDelta.y : event.angleDelta.x
                gallery.contentX = Math.max(0, Math.min(gallery.contentWidth - gallery.width, gallery.contentX - step))
            }
        }
    }

    // The appearance in use, if the setup is, or its first.
    function desktopOf(setup) {
        return setup.appearances.some(one => one.name === setups.running) ? setups.running : setup.appearances[0].name
    }

    Rectangle {
        id: line
        y: 184
        width: parent.width
        height: 1
        color: Qt.alpha(root.textColor, 0.15)
    }

    Item {
        id: details
        visible: root.chosen !== null
        anchors { top: line.bottom; bottom: footer.top; left: parent.left; right: parent.right; margins: 20; topMargin: 14 }

        Label {
            id: heading
            width: parent.width - actions.width - 16
            text: root.chosen?.title ?? ""
            font.pixelSize: 20
            elide: Text.ElideRight
        }
        Label {
            y: 28
            width: parent.width - actions.width - 16
            text: root.chosen?.description ?? ""
            color: root.secondaryColor
            elide: Text.ElideRight
        }
        Row {
            id: actions
            anchors.right: parent.right
            spacing: 8
            Segments {
                visible: (root.chosen?.appearances.length ?? 0) > 1
                window: root
                choices: root.chosen?.appearances ?? []
                chosen: setups.running
                onPicked: name => setups.use(name)
            }
            Button {
                readonly property bool current: root.chosen !== null && root.chosen.name === root.runningSetup?.name
                isDefault: !current
                enabled: !current && !setups.busy
                text: current ? root.word("in_use", "In use") : root.word("use", "Use This Setup")
                onClicked: setups.use(root.desktopOf(root.chosen))
            }
        }

        Segments {
            y: 56
            window: root
            choices: [
                { name: "features", title: root.word("features", "Features") },
                { name: "words", title: root.word("words", "Words") }
            ]
            chosen: root.page
            onPicked: name => root.page = name
        }

        Item {
            anchors { fill: parent; topMargin: 88 }
            FeaturesPage {
                anchors.fill: parent
                visible: root.page === "features"
                setup: root.chosen
                window: root
            }
            WordsPage {
                anchors.fill: parent
                visible: root.page === "words"
                setup: root.chosen
                window: root
            }
        }
    }

    Rectangle {
        id: footer
        anchors.bottom: parent.bottom
        width: parent.width
        height: 46
        color: Qt.alpha(root.textColor, 0.04)

        Label {
            anchors { left: parent.left; leftMargin: 20; right: buttons.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
            elide: Text.ElideRight
            text: setups.problem !== "" ? setups.problem
                : root.asking === "reset" ? root.word("reset_question", "Set “%1” back to how it came?").arg(root.chosen?.title ?? "")
                : root.asking === "remove" ? root.word("remove_question", "Remove “%1” for good?").arg(root.chosen?.title ?? "")
                : ""
            color: setups.problem !== "" ? "#c03030" : root.textColor
        }
        Row {
            id: buttons
            anchors { right: parent.right; rightMargin: 20; verticalCenter: parent.verticalCenter }
            spacing: 8

            TextField {
                id: newName
                visible: root.asking === "copy"
                window: root
                width: 220
                placeholder: root.word("copy_name", "Name of the new setup")
                onAccepted: root.answer()
            }
            Button {
                visible: root.asking !== ""
                text: root.word("cancel", "Cancel")
                onClicked: root.asking = ""
            }
            Button {
                visible: root.asking !== ""
                isDefault: true
                enabled: !setups.busy && (root.asking !== "copy" || newName.text.trim() !== "")
                text: root.asking === "copy" ? root.word("save", "Save")
                    : root.asking === "reset" ? root.word("reset", "Reset") : root.word("remove", "Remove")
                onClicked: root.answer()
            }
            Button {
                visible: root.asking === "" && (root.chosen?.own ?? false)
                enabled: !setups.busy
                text: root.word("remove_open", "Remove…")
                onClicked: root.asking = "remove"
            }
            Button {
                visible: root.asking === ""
                enabled: !setups.busy && (root.chosen?.changed ?? false)
                text: root.word("reset_open", "Reset to Original…")
                onClicked: root.asking = "reset"
            }
            Button {
                visible: root.asking === ""
                enabled: !setups.busy && root.chosen !== null
                text: root.word("copy_open", "Save as New Setup…")
                onClicked: {
                    newName.text = ""
                    root.asking = "copy"
                    newName.input.forceActiveFocus()
                }
            }
        }
    }

    onChosenNameChanged: asking = ""
    // Settings or another program may have changed something meanwhile.
    onActiveChanged: {
        if (active && !setups.busy) {
            setups.run(["list"])
        }
    }

    function answer() {
        const what = asking
        asking = ""
        setups.run(what === "copy" ? ["copy", chosen.name, newName.text] : [what, chosen.name])
    }
}
