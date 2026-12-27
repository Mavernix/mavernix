// The Setups window: a gallery of whole desktops, and a page for each with
// what it does. A choice is written at once, also for a setup that is not in
// use. `settings` and `setups` come from main.cpp.
//
// It is drawn with the theme's own controls ([controls] and [dialog]), as
// the programs around it are.

import QtQuick
import QtQuick.Window
import "../../../shell" as Shell
import "../../../shell/ThemeValues.js" as ThemeValues

Window {
    id: root

    readonly property var controls: settings.theme.controls ?? ({})
    readonly property var buttonLooks: settings.theme.dialog
    readonly property var fonts: settings.theme.fonts
    readonly property string themeDirectory: settings.theme_directory
    readonly property string fontFamily: fonts.interface.family
    readonly property int fontSize: fonts.interface.size
    readonly property int smallFontSize: fonts.dialog_text?.size ?? fontSize - 2
    readonly property color textColor: ThemeValues.color(controls.text_color ?? "#202020")
    readonly property color secondaryColor: Qt.alpha(textColor, 0.6)
    readonly property color baseColor: ThemeValues.color(controls.base_color ?? "#ffffff")
    readonly property color accentColor: ThemeValues.color(controls.highlight_color ?? "#3a6ea5")
    readonly property color accentTextColor: ThemeValues.color(controls.highlight_text_color ?? "#ffffff")
    readonly property color lineColor: Qt.alpha(textColor, 0.25)

    // A button's picture has room around it; one drawn from colours has not.
    readonly property int buttonGap: buttonLooks.button?.image !== undefined ? 0 : 8

    readonly property int buttonMargin: buttonGap > 0 ? 20 : 14

    readonly property var words: (settings.config.setups ?? ({})).words ?? ({})
    function word(key, fallback) {
        return words[key] ?? fallback
    }

    property string chosenName: ""
    readonly property var chosen: setups.all.find(one => one.name === chosenName) ?? null
    readonly property var runningSetup:
        setups.all.find(one => one.appearances.some(appearance => appearance.name === setups.running)) ?? null
    readonly property bool chosenRuns: chosen !== null && chosen.name === runningSetup?.name
    // The appearance picked for a setup that is not in use yet.
    property string wantedAppearance: ""
    // "gallery", or "edit" for the chosen one's features.
    property string page: "gallery"
    // "create", "copy", "reset" or "remove" while its question shows.
    property string asking: ""
    function edit(name) {
        chosenName = name
        page = "edit"
    }

    title: page === "edit" && chosen !== null ? chosen.title : (settings.config.setups ?? ({})).name ?? "Setups"
    width: 820
    height: 590
    minimumWidth: 700
    minimumHeight: 520
    visible: true
    color: ThemeValues.color(controls.window_color ?? "#efefef")

    Connections {
        target: setups
        function onChanged() {
            if (root.chosen === null) {
                root.page = "gallery"
                root.chosenName = (root.runningSetup ?? setups.all[0])?.name ?? ""
            }
        }
        function onCreated(name) {
            root.edit(name)
            // Used at once, it shows every change as it is made.
            if (root.useCreated) {
                setups.use(name)
            }
        }
    }

    GalleryPage {
        anchors.fill: parent
        visible: root.page === "gallery"
        window: root
    }
    // Made only for a setup there is.
    Loader {
        anchors.fill: parent
        active: root.chosen !== null
        visible: root.page === "edit"
        sourceComponent: EditPage {
            window: root
        }
    }

    // The appearance picked, or the one in use if the setup is, or its first.
    function desktopOf(setup) {
        const names = setup.appearances.map(one => one.name)
        return names.includes(wantedAppearance) ? wantedAppearance
            : names.includes(setups.running) ? setups.running : names[0]
    }

    // --- Over the window -------------------------------------------------------------

    // What went wrong, until it is read.
    Sheet {
        id: problemSheet
        window: root
        open: setups.problem !== "" && !seen
        property bool seen: false
        title: root.word("problem", "That did not work.")
        text: setups.problem
        action: root.word("ok", "OK")
        onAccepted: seen = true
        onRefused: seen = true
        Connections {
            target: setups
            function onProblemChanged() { problemSheet.seen = false }
        }
    }

    Sheet {
        id: question
        window: root
        open: ["copy", "reset", "remove"].includes(root.asking)
        // Kept while it slides away.
        property string shown: ""
        Connections {
            target: root
            function onAskingChanged() {
                if (question.open) {
                    question.shown = root.asking
                }
            }
        }
        wantsName: shown === "copy"
        placeholder: root.word("copy_name", "Name")
        title: (shown === "copy" ? root.word("copy_question", "Duplicate “%1”")
            : shown === "reset" ? root.word("reset_question", "Set “%1” back to how it came?")
            : root.word("remove_question", "Remove “%1” for good?")).arg(root.chosen?.title ?? "")
        text: shown === "copy" ? root.word("copy_text", "It starts with everything as it is now, and keeps its own changes from then on.")
            : shown === "reset" ? root.word("reset_text", "Your changes to its features and words are lost. Keyboard, screens and the programs in the Dock stay.")
            : root.word("remove_text", "You can’t undo this.")
        action: shown === "copy" ? root.word("copy", "Duplicate")
            : shown === "reset" ? root.word("reset", "Restore") : root.word("remove", "Remove")
        onRefused: root.asking = ""
        onAccepted: {
            root.asking = ""
            root.useCreated = false
            setups.run(shown === "copy" ? ["copy", root.chosen.name, name] : [shown, root.chosen.name])
        }
    }

    property bool useCreated: false
    NewSetupSheet {
        id: newSetup
        window: root
        open: root.asking === "create"
        onRefused: root.asking = ""
        onAccepted: {
            root.asking = ""
            root.useCreated = useAtOnce
            setups.run(["create", base.name, name].concat(startAs !== "" ? [startAs] : []))
        }
    }

    // The menu of the pop-up button that was pressed: over it, the choice
    // that holds on top of the button's own text.
    function openMenu(button) {
        const looks = settings.theme.menu
        const place = button.mapToItem(menuLayer, 0, 0)
        const row = Math.max(0, button.index)
        menuLayer.button = button
        menu.items = button.choices.map((choice, index) => ({
            id: index, label: choice.title, enabled: !choice.blocked, separator: false, checkable: true,
            checked: index === button.index, shortcut: [], children: []
        }))
        menuLayer.wantedX = place.x + button.textInset - looks.text_inset
        menuLayer.wantedY = place.y + (button.height - looks.item_height) / 2 - looks.padding - row * looks.item_height
        menuLayer.leastWidth = button.width
        menuLayer.visible = true
        menuLayer.forceActiveFocus()
    }
    Item {
        id: menuLayer
        property var button: null
        property real wantedX: 0
        property real wantedY: 0
        property real leastWidth: 0
        anchors.fill: parent
        visible: false

        Keys.onEscapePressed: visible = false
        Keys.onUpPressed: menu.moveMark(-1)
        Keys.onDownPressed: menu.moveMark(1)
        Keys.onReturnPressed: menu.chooseMarked()
        Keys.onEnterPressed: menu.chooseMarked()

        MouseArea {
            anchors.fill: parent
            onPressed: menuLayer.visible = false
            onWheel: wheel => wheel.accepted = true
        }
        Shell.MenuBox {
            id: menu
            settings: root.menuSettings
            x: Math.round(Math.max(4, Math.min(menuLayer.width - width - 4, menuLayer.wantedX)))
            y: Math.round(Math.max(4, Math.min(menuLayer.height - height - 4, menuLayer.wantedY)))
            width: Math.ceil(Math.max(widestRow, menuLayer.leastWidth))
            onChosen: id => {
                menuLayer.visible = false
                const choice = menuLayer.button.choices[id]
                if (choice.name !== menuLayer.button.chosen) {
                    menuLayer.button.picked(choice.name)
                }
            }
        }
    }
    // The menus' own letters are the menu bar's; a pop-up has the window's.
    readonly property var menuSettings: Object.assign({}, settings, {
        theme: Object.assign({}, settings.theme, { fonts: Object.assign({}, fonts, { menu: fonts.interface }) })
    })

    onChosenNameChanged: {
        asking = ""
        wantedAppearance = ""
    }
    // Settings or another program may have changed something meanwhile.
    onActiveChanged: {
        if (active && !setups.busy) {
            setups.run(["list"])
        }
    }
}
