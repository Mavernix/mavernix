// The icons of one setup: the icon themes for programs and for the desktop's
// own parts, and single programs' icons and names.

import QtQuick
import Qt.labs.platform as Platform

Item {
    id: page

    required property var setup
    required property var window
    // Shows only the programs with this in their name.
    property string wanted: ""

    property string pickedId: ""
    readonly property var icons: setup?.app_icons ?? ({})
    readonly property var names: setup?.app_names ?? ({})
    function isChanged(id) {
        return icons[id] !== setup?.original_app_icons[id] || names[id] !== setup?.original_app_names[id]
    }
    // Those changed come first.
    readonly property var shown: {
        const text = wanted.trim().toLowerCase()
        const found = programs.all.filter(one => text === ""
            || [one.name, one.id, names[one.id] ?? ""].some(part => part.toLowerCase().includes(text)))
        const own = one => icons[one.id] !== undefined || names[one.id] !== undefined
        return [...found.filter(own), ...found.filter(one => !own(one))]
    }
    readonly property var picked: shown.find(one => one.id === pickedId) ?? shown[0] ?? null
    readonly property string pickedIcon: picked !== null ? icons[picked.id] ?? "" : ""
    // The chosen one, unless its file or name is gone: then the program's
    // own, as the shell does it.
    function iconOf(program) {
        const chosen = icons[program.id] ?? ""
        return chosen !== "" && programs.canShow(chosen) ? chosen : program.icon
    }

    component Words: Text {
        color: page.window.textColor
        font.family: page.window.fontFamily
        font.pixelSize: page.window.fontSize
        textFormat: Text.PlainText
        elide: Text.ElideRight
    }
    component IconThemeRow: Item {
        id: row
        required property string key
        required property string label
        width: page.width
        height: 28
        Words {
            width: 170
            anchors.verticalCenter: parent.verticalCenter
            horizontalAlignment: Text.AlignRight
            text: row.label
        }
        PopupButton {
            x: 180
            width: Math.min(implicitWidth, row.width - x)
            anchors.verticalCenter: parent.verticalCenter
            enabled: !setups.busy
            window: page.window
            choices: {
                const own = page.setup?.own_icon_theme ?? ""
                return [{ name: "", title: page.window.word("icons_own", "The theme’s own") + (own !== "" ? " (" + own + ")" : "") }]
                    .concat(programs.iconThemes)
            }
            chosen: page.setup?.icon_themes[row.key] ?? ""
            // One picked before that is gone since.
            otherwise: chosen
            onPicked: name => setups.run(["icon-theme", page.setup.name, row.key, name])
        }
    }

    Column {
        id: themes
        width: parent.width
        IconThemeRow {
            key: "programs"
            label: page.window.word("icons_programs", "Icons in programs:")
        }
        IconThemeRow {
            key: "dock_and_menu_bar"
            label: page.window.word("icons_dock", "In the Dock and menu bar:")
        }
    }

    Well {
        id: well
        anchors { top: themes.bottom; topMargin: 8; bottom: from.top; bottomMargin: 8; left: parent.left }
        width: Math.round(parent.width * 0.45)
        window: page.window
        ListView {
            id: list
            anchors.fill: parent
            boundsBehavior: Flickable.StopAtBounds
            model: page.shown
            delegate: Item {
                id: line
                required property var modelData
                readonly property bool holds: modelData.id === page.picked?.id
                width: list.width
                height: 28
                SelectedFill {
                    anchors.fill: parent
                    visible: line.holds
                    window: page.window
                }
                Rectangle {
                    visible: page.isChanged(line.modelData.id)
                    x: 7
                    anchors.verticalCenter: parent.verticalCenter
                    width: 7
                    height: 7
                    radius: 3.5
                    color: line.holds ? page.window.accentTextColor : page.window.accentColor
                }
                Image {
                    x: 20
                    anchors.verticalCenter: parent.verticalCenter
                    width: 22
                    height: 22
                    fillMode: Image.Pad
                    sourceSize { width: 22; height: 22 }
                    source: programs.picture(page.iconOf(line.modelData))
                }
                Words {
                    x: 50
                    width: parent.width - x - 12
                    anchors.verticalCenter: parent.verticalCenter
                    text: page.names[line.modelData.id] ?? line.modelData.name
                    color: line.holds ? page.window.accentTextColor : page.window.textColor
                }
                MouseArea {
                    anchors.fill: parent
                    // A name being typed is kept first.
                    onPressed: {
                        nameField.keep()
                        page.pickedId = line.modelData.id
                    }
                }
            }
        }
        ScrollMark {
            list: list
            window: page.window
        }
        Words {
            anchors.centerIn: parent
            visible: page.shown.length === 0
            color: page.window.secondaryColor
            text: page.window.word("no_program", "No app like that.")
        }
    }

    Column {
        anchors { top: well.top; left: well.right; leftMargin: 16; right: parent.right }
        visible: page.picked !== null
        spacing: 8

        Image {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 80
            height: 80
            // A smaller picture keeps its size, and the rest its place.
            fillMode: Image.Pad
            sourceSize { width: 80; height: 80 }
            source: page.picked !== null ? programs.picture(page.iconOf(page.picked)) : ""
        }
        Words {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            font.bold: true
            text: page.picked !== null ? page.names[page.picked.id] ?? page.picked.name : ""
        }
        Words {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideMiddle
            color: page.window.secondaryColor
            font.pixelSize: page.window.smallFontSize
            text: page.pickedIcon === "" ? page.window.word("icon_original", "The app’s own icon")
                : !programs.canShow(page.pickedIcon) ? page.window.word("icon_gone", "The chosen icon is not there any more")
                : page.pickedIcon.split("/").pop()
        }
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: page.window.buttonGap
            ThemedButton {
                window: page.window
                enabled: !setups.busy
                text: page.window.word("choose_icon", "Choose…")
                onClicked: {
                    page.window.iconFor = page.picked
                    page.window.asking = "icon"
                }
            }
            ThemedButton {
                window: page.window
                enabled: !setups.busy
                text: page.window.word("choose_picture", "Picture…")
                onClicked: {
                    page.window.iconFor = page.picked
                    openPicture.open()
                }
            }
            ThemedButton {
                window: page.window
                enabled: !setups.busy && page.pickedIcon !== ""
                text: page.window.word("icon_restore", "Original")
                onClicked: setups.run(["app-icon", page.setup.name, page.picked.id, ""])
            }
        }
        Words {
            id: unreadable
            width: parent.width
            visible: false
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: page.window.smallFontSize
            text: page.window.word("icon_unreadable", "This file is not a picture that can be shown as an icon.")
        }
        Item {
            width: parent.width
            height: nameField.height + 8
            Words {
                id: nameLabel
                anchors.verticalCenter: nameField.verticalCenter
                text: page.window.word("name", "Name:")
            }
            TextField {
                id: nameField
                y: 4
                x: nameLabel.width + 8
                width: parent.width - x - 4
                window: page.window
                placeholder: page.picked?.name ?? ""
                readonly property string held: page.picked !== null ? page.names[page.picked.id] ?? "" : ""
                // The program the text belongs to.
                property string programId: ""
                function show() {
                    programId = page.picked?.id ?? ""
                    text = held
                }
                function keep() {
                    const typed = text.trim()
                    const program = programs.all.find(one => one.id === programId)
                    const name = typed === program?.name ? "" : typed
                    if (programId !== "" && name !== (page.names[programId] ?? "")) {
                        setups.run(["app-name", page.setup.name, programId, name])
                    }
                }
                onHeldChanged: show()
                onAccepted: keep()
                input.onActiveFocusChanged: {
                    if (!input.activeFocus) {
                        keep()
                    }
                }
                Component.onCompleted: show()
                Connections {
                    target: page
                    function onPickedChanged() {
                        if (nameField.programId !== (page.picked?.id ?? "")) {
                            nameField.show()
                        }
                    }
                }
            }
        }
        CheckBox {
            window: page.window
            enabled: !setups.busy
            text: page.window.word("in_app_grid", "In the app grid (every setup)")
            checked: page.picked !== null && !setups.hiddenApps.includes(page.picked.id)
            onClicked: setups.run(["app-shown", page.setup.name, page.picked.id, checked ? "no" : "yes"])
        }
    }

    PopupButton {
        id: from
        anchors { bottom: parent.bottom; left: parent.left }
        width: Math.min(implicitWidth, page.width)
        window: page.window
        choices: setups.all.filter(one => one.name !== page.setup?.name
            && Object.keys(one.app_icons).length + Object.keys(one.app_names).length > 0)
        enabled: !setups.busy && choices.length > 0
        chosen: ""
        otherwise: page.window.word("icons_from", "Use Icons From…")
        onPicked: name => {
            page.window.iconsSource = setups.all.find(one => one.name === name)
            page.window.asking = "icons-from"
        }
    }

    Row {
        anchors { right: parent.right; rightMargin: page.window.buttonMargin - 20; verticalCenter: from.verticalCenter }
        spacing: page.window.buttonGap
        ThemedButton {
            window: page.window
            enabled: !setups.busy
            text: page.window.word("icons_import", "Import Icons…")
            onClicked: page.window.chooseIcons()
        }
        ThemedButton {
            window: page.window
            enabled: !setups.busy && Object.keys(page.icons).length + Object.keys(page.names).length > 0
            text: page.window.word("icons_export", "Export Icons…")
            onClicked: page.window.asking = "export-icons"
        }
    }

    Platform.FileDialog {
        id: openPicture
        title: page.window.word("picture_title", "Choose a Picture")
        folder: Platform.StandardPaths.writableLocation(Platform.StandardPaths.PicturesLocation)
        nameFilters: [page.window.word("pictures", "Pictures") + " (*.png *.svg *.jpg *.jpeg *.webp *.ico *.icns *.gif *.bmp *.xpm)"]
        onAccepted: {
            const path = setups.pathOf(file)
            unreadable.visible = !programs.canShow(path)
            if (!unreadable.visible) {
                setups.run(["app-icon", page.setup.name, page.window.iconFor.id, path])
            }
        }
    }
    onPickedIdChanged: unreadable.visible = false
}
