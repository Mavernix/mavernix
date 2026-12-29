// One setup, feature by feature. On the left what it looks like and the
// parts of the desktop, each with how many of its features were changed; on
// the right one line per feature, and under them what the one in question
// does. The lines come from the features' own files (docs/features.md): a
// new feature shows here without a change to this program.

import QtQuick
import "../../../shell" as Shell

Item {
    id: page

    required property var window
    readonly property var setup: window.chosen

    // "all", "changed", "parts", "icons", "words", "look", or a part of the desktop.
    property string shown: "all"
    property string wanted: ""
    // The feature explained under the list.
    property string explained: ""

    readonly property var features: setup?.features ?? []
    function isChanged(feature) {
        return feature.chosen !== feature.original
    }
    // The programs whose icon or name is not as the setup came.
    readonly property int changedPrograms: {
        if (setup === null) {
            return 0
        }
        const differ = (held, original) => Object.keys(Object.assign({}, held, original))
            .filter(id => held[id] !== original[id])
        return new Set([...differ(setup.app_icons, setup.original_app_icons),
            ...differ(setup.app_names, setup.original_app_names)]).size
    }
    readonly property var places: {
        const areas = [...new Set(features.map(one => one.area))].sort((one, other) => one.localeCompare(other))
        const count = list => list.filter(isChanged).length
        return [
            { name: "all", title: window.word("all", "All Features"), count: 0 },
            { name: "changed", title: window.word("changed_ones", "Changed"), count: count(features) },
            { name: "", title: "", count: 0 },
            ...areas.map(area => ({ name: area, title: area, count: count(features.filter(one => one.area === area)) })),
            { name: "", title: "", count: 0 },
            { name: "parts", title: window.word("parts", "Parts"),
              count: (setup?.parts ?? []).filter(isChanged).length },
            { name: "icons", title: window.word("icons", "Icons"), count: changedPrograms },
            { name: "words", title: window.word("words", "Words"), count: 0 },
            { name: "look", title: window.word("look", "Look & Login"),
              count: (setup?.font ?? "") !== (setup?.original_font ?? "") ? 1 : 0 }
        ]
    }

    // The lines: a heading per part, unless just one shows, and its features.
    readonly property var lines: {
        const text = wanted.trim().toLowerCase()
        const found = features.filter(one => text !== ""
            ? [one.title, one.summary, one.area, ...one.variants.map(variant => variant.title)]
                .some(part => part.toLowerCase().includes(text))
            : shown === "all" || (shown === "changed" ? isChanged(one) : one.area === shown))
        const result = []
        for (const area of [...new Set(found.map(one => one.area))].sort((one, other) => one.localeCompare(other))) {
            if (area !== shown || text !== "") {
                result.push({ heading: area })
            }
            result.push(...found.filter(one => one.area === area).map(feature => ({ feature: feature })))
        }
        return result
    }
    readonly property var explainedFeature:
        (lines.find(one => one.feature?.name === explained) ?? lines.find(one => one.feature !== undefined))?.feature ?? null

    onVisibleChanged: {
        if (visible) {
            shown = window.wantedPlace !== "" ? window.wantedPlace : "all"
            window.wantedPlace = ""
            search.text = ""
            explained = ""
        }
    }

    component Words: Text {
        color: page.window.textColor
        font.family: page.window.fontFamily
        font.pixelSize: page.window.fontSize
        elide: Text.ElideRight
    }
    component SmallWords: Words {
        color: page.window.secondaryColor
        font.pixelSize: page.window.smallFontSize
    }

    // --- The setup and the parts of its desktop --------------------------------------

    Item {
        id: side
        x: 20
        y: 14
        width: 190
        height: parent.height - y - 14

        ThemedButton {
            id: back
            x: page.window.buttonMargin - 20
            window: page.window
            text: page.window.word("show_all", "Show All")
            onClicked: page.window.page = "gallery"
        }
        SetupPicture {
            id: picture
            anchors { top: back.bottom; topMargin: 8 }
            width: parent.width
            setup: page.setup
        }
        Words {
            id: title
            anchors { top: picture.bottom; topMargin: 9 }
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: page.setup?.title ?? ""
            font.bold: true
        }
        SmallWords {
            id: state
            anchors { top: title.bottom; topMargin: 3 }
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: page.window.chosenRuns ? page.window.word("in_use_note", "In use. Changes show at once.")
                : page.window.word("not_in_use_note", "Not in use. Changes show once you use it.")
        }
        AppearancePicker {
            id: appearance
            anchors { top: state.bottom; topMargin: 8; horizontalCenter: parent.horizontalCenter }
            height: visible ? implicitHeight : 0
            window: page.window
        }
        UseButton {
            id: use
            anchors { top: appearance.bottom; topMargin: page.window.chosenRuns ? 0 : 4; horizontalCenter: parent.horizontalCenter }
            visible: !page.window.chosenRuns
            height: visible ? page.window.buttonLooks.button_height : 0
            window: page.window
        }

        Well {
            anchors { top: use.bottom; topMargin: 10; bottom: parent.bottom; left: parent.left; right: parent.right }
            window: page.window
            ListView {
                id: places
                anchors.fill: parent
                topMargin: 3
                bottomMargin: 3
                boundsBehavior: Flickable.StopAtBounds
                model: page.places.length
                delegate: Item {
                    id: place
                    required property int index
                    readonly property var held: page.places[index] ?? ({ name: "", title: "", count: 0 })
                    readonly property bool holds: held.name !== "" && page.shown === held.name && page.wanted === ""
                    width: places.width
                    height: held.name === "" ? 9 : 21
                    SelectedFill {
                        anchors.fill: parent
                        visible: place.holds
                        window: page.window
                    }
                    Rectangle {
                        visible: place.held.name === ""
                        y: 4
                        x: 10
                        width: parent.width - 20
                        height: 1
                        color: Qt.alpha(page.window.textColor, 0.12)
                    }
                    Words {
                        x: 10
                        width: parent.width - 44
                        anchors.verticalCenter: parent.verticalCenter
                        text: place.held.title
                        color: place.holds ? page.window.accentTextColor : page.window.textColor
                    }
                    SmallWords {
                        anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
                        visible: place.held.count > 0
                        text: place.held.count
                        color: place.holds ? page.window.accentTextColor : page.window.secondaryColor
                    }
                    MouseArea {
                        anchors.fill: parent
                        enabled: place.held.name !== ""
                        onClicked: {
                            search.text = ""
                            page.shown = place.held.name
                            table.contentY = 0
                        }
                    }
                }
            }
            ScrollMark {
                list: places
                window: page.window
            }
        }
    }

    // --- The features ------------------------------------------------------------------

    Item {
        id: main
        anchors { left: side.right; leftMargin: 14; right: parent.right; rightMargin: 20; top: parent.top; bottom: parent.bottom }
        anchors { topMargin: 14; bottomMargin: 10 }
        readonly property bool showsWords: page.shown === "words" && page.wanted === ""
        readonly property bool showsParts: page.shown === "parts" && page.wanted === ""
        // The field searches the programs there.
        readonly property bool showsIcons: page.shown === "icons"
        readonly property bool showsLook: page.shown === "look" && page.wanted === ""

        Words {
            anchors { left: parent.left; verticalCenter: search.verticalCenter }
            width: parent.width - search.width - 12
            font.bold: true
            text: page.wanted !== "" ? page.window.word("found", "Found")
                : page.places.find(one => one.name === page.shown)?.title ?? ""
        }
        TextField {
            id: search
            anchors.right: parent.right
            y: 4
            width: 190
            window: page.window
            placeholder: page.window.word("search", "Search")
            onTextChanged: page.wanted = main.showsIcons ? "" : text
            input.Keys.onEscapePressed: text = ""
        }

        Well {
            id: well
            anchors { top: search.bottom; topMargin: 10; bottom: about.top; bottomMargin: 8; left: parent.left; right: parent.right }
            visible: !main.showsWords && !main.showsIcons && !main.showsParts && !main.showsLook
            window: page.window

            ListView {
                id: table
                anchors.fill: parent
                boundsBehavior: Flickable.StopAtBounds
                model: page.lines.length
                delegate: Item {
                    id: line
                    required property int index
                    readonly property var held: page.lines[index] ?? ({ heading: "" })
                    readonly property var feature: held.feature ?? null
                    readonly property bool changed: feature !== null && page.isChanged(feature)
                    // Just "off" and "on" make a tick box.
                    readonly property bool isSwitch: feature !== null && feature.chosen !== "" && feature.variants.length === 2
                        && feature.variants.every(one => one.name === "off" || one.name === "on")
                    readonly property real middle: Math.round(width * 0.52)
                    width: table.width
                    height: feature === null ? 24 : 29

                    // A heading like a list's, and every other line tinted.
                    Rectangle {
                        anchors.fill: parent
                        color: line.feature === null ? Qt.alpha(page.window.textColor, 0.09)
                            : line.feature.name === page.explained ? Qt.alpha(page.window.accentColor, 0.18)
                            : line.index % 2 === 0 ? Qt.alpha(page.window.textColor, 0.035) : "transparent"
                    }
                    Words {
                        x: 10
                        anchors.verticalCenter: parent.verticalCenter
                        visible: line.feature === null
                        text: line.held.heading ?? ""
                        font.pixelSize: page.window.smallFontSize
                        font.bold: true
                    }

                    HoverHandler {
                        onHoveredChanged: {
                            if (hovered && line.feature !== null) {
                                page.explained = line.feature.name
                            }
                        }
                    }
                    Rectangle {
                        visible: line.changed
                        x: 9
                        anchors.verticalCenter: parent.verticalCenter
                        width: 7
                        height: 7
                        radius: 3.5
                        color: page.window.accentColor
                    }
                    Words {
                        x: 24
                        width: line.middle - x - 8
                        anchors.verticalCenter: parent.verticalCenter
                        visible: line.feature !== null
                        text: line.feature?.title ?? ""
                    }
                    CheckBox {
                        x: line.middle
                        anchors.verticalCenter: parent.verticalCenter
                        visible: line.isSwitch
                        enabled: !line.feature?.variants.find(one => one.name === (checked ? "off" : "on"))?.blocked
                        window: page.window
                        text: line.feature?.variants.find(one => one.name === line.feature.chosen)?.title ?? ""
                        checked: line.feature?.chosen === "on"
                        onClicked: page.pick(line.feature, checked ? "off" : "on")
                    }
                    PopupButton {
                        x: line.middle
                        width: Math.min(implicitWidth, line.width - x - 14)
                        anchors.verticalCenter: parent.verticalCenter
                        visible: line.feature !== null && !line.isSwitch
                        window: page.window
                        choices: line.feature?.variants ?? []
                        chosen: line.feature?.chosen ?? ""
                        otherwise: line.feature?.chosen === "" ? page.window.word("custom", "Custom") : ""
                        onPicked: name => page.pick(line.feature, name)
                    }
                }
            }
            SmallWords {
                anchors.centerIn: parent
                visible: page.lines.length === 0
                text: page.wanted !== "" ? page.window.word("none_found", "No feature like that.")
                    : page.window.word("none_changed", "Nothing changed: it is as it came.")
            }
            ScrollMark {
                list: table
                window: page.window
            }
        }

        // What the feature in question does, in a place of its own, so the
        // lines above stay short.
        Item {
            id: about
            anchors { bottom: buttons.top; bottomMargin: 6; left: parent.left; right: parent.right }
            height: 52
            visible: !main.showsWords && !main.showsIcons && !main.showsParts && !main.showsLook && page.explainedFeature !== null
            readonly property var feature: page.explainedFeature
            readonly property var held: feature?.variants.find(one => one.name === feature.chosen)
            readonly property var original: feature?.variants.find(one => one.name === feature.original)

            Words {
                id: aboutTitle
                width: parent.width - restore.width - 8
                text: (about.feature?.title ?? "") + (about.held !== undefined ? ": " + about.held.title : "")
                font.pixelSize: page.window.smallFontSize
                font.bold: true
            }
            SmallWords {
                anchors { top: aboutTitle.bottom; topMargin: 3 }
                width: parent.width - restore.width - 8
                wrapMode: Text.Wrap
                maximumLineCount: 2
                text: [
                    about.held?.blocked || about.feature?.variants.find(one => one.blocked)?.blocked || "",
                    about.held?.summary || about.feature?.summary || "",
                    about.feature?.shared ? page.window.word("in_every_setup", "The same in every setup.") : "",
                    about.held?.since ? page.window.word("since", "As in %1.").arg(about.held.since) : "",
                    about.original !== undefined && page.isChanged(about.feature)
                        ? page.window.word("originally", "Originally: %1.").arg(about.original.title) : ""
                ].filter(one => one !== "").join(" ")
            }
            ThemedButton {
                id: restore
                anchors.right: parent.right
                anchors.rightMargin: page.window.buttonMargin - 20
                y: -2
                window: page.window
                visible: about.original !== undefined && page.isChanged(about.feature)
                text: page.window.word("restore_one", "Restore")
                onClicked: page.pick(about.feature, about.feature.original)
            }
        }

        WordsPage {
            anchors { top: search.bottom; topMargin: 10; bottom: buttons.top; bottomMargin: 8; left: parent.left; right: parent.right }
            visible: main.showsWords
            setup: page.setup
            window: page.window
        }

        PartsPage {
            anchors { top: search.bottom; topMargin: 10; bottom: buttons.top; bottomMargin: 8; left: parent.left; right: parent.right }
            visible: main.showsParts
            setup: page.setup
            window: page.window
        }

        IconsPage {
            anchors { top: search.bottom; topMargin: 10; bottom: buttons.top; bottomMargin: 8; left: parent.left; right: parent.right }
            visible: main.showsIcons
            setup: page.setup
            window: page.window
            wanted: main.showsIcons ? search.text : ""
        }

        LookPage {
            anchors { top: search.bottom; topMargin: 10; bottom: buttons.top; bottomMargin: 8; left: parent.left; right: parent.right }
            visible: main.showsLook
            setup: page.setup
            window: page.window
        }

        Row {
            id: buttons
            anchors { bottom: parent.bottom; right: parent.right; rightMargin: page.window.buttonMargin - 20 }
            spacing: page.window.buttonGap
            ThemedButton {
                window: page.window
                visible: page.setup?.own ?? false
                enabled: !setups.busy && !page.window.chosenRuns
                text: page.window.word("remove_open", "Remove…")
                onClicked: page.window.asking = "remove"
            }
            ThemedButton {
                window: page.window
                enabled: !setups.busy && (page.setup?.changed ?? false)
                text: page.window.word("reset_open", "Restore All…")
                onClicked: page.window.asking = "reset"
            }
            ThemedButton {
                window: page.window
                enabled: !setups.busy
                text: page.window.word("copy_open", "Duplicate…")
                onClicked: page.window.asking = "copy"
            }
            ThemedButton {
                window: page.window
                enabled: !setups.busy
                text: page.window.word("export_open", "Export…")
                onClicked: page.window.asking = "export"
            }
        }
    }

    function pick(feature, variant) {
        explained = feature.name
        setups.pick(setup.name, feature.name, variant)
    }
}
