// The "Force Quit Applications" dialog opened from the Apple menu
// (action = "force_quit", shortcut Alt+Super+Esc). Styled with the theme's
// [window] frame and [dialog] controls.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import Quickshell
import Quickshell.Wayland
import Shell.Native
import "ApplicationEntry.js" as ApplicationEntry
import "ApplicationName.js" as ApplicationName
import "ThemeValues.js" as ThemeValues

PanelWindow {
    id: overlay

    required property var settings
    required property var choices

    IconSource {
        id: themeIcons
        choices: overlay.choices
    }

    RunningApps {
        id: runningApps
    }

    property bool open: false
    property int selectedIndex: -1
    // The app the dialog is asking about before it is force quit, as macOS
    // asks: null while no question is shown.
    property var confirming: null

    readonly property var theme: settings.theme
    readonly property var looks: theme.dialog ?? ({})
    readonly property var frame: theme.window
    readonly property string themeDirectory: settings.theme_directory
    readonly property real panelHeight: theme.panel?.height ?? 0
    readonly property real titleBarHeight: (looks.title_bar ?? false) ? frame.titlebar.height : 0
    readonly property var buttonInset: looks.button_inset ?? [16, 14]
    readonly property var words: settings.config.panel?.force_quit_words ?? ({})
    // The list takes the colours of the theme's text views.
    readonly property var controls: theme.controls ?? ({})
    readonly property color listBackground: ThemeValues.color(controls.base_color ?? "#ffffff")
    readonly property color listText: ThemeValues.color(controls.text_color ?? looks.text_color ?? "#000000")
    readonly property color listSelection: ThemeValues.color(controls.highlight_color ?? "#3a70d7")
    readonly property color listSelectionText: ThemeValues.color(controls.highlight_text_color ?? "#ffffff")

    readonly property var listedApps: runningApps.apps.map(app => {
        const entry = app.appId !== "" ? ApplicationEntry.of(DesktopEntries, app.appId) : null
        const friendly = entry !== null
            ? ApplicationName.of(entry, overlay.choices)
            : (app.appId !== "" ? app.appId : app.title)
        const iconSource = entry !== null
            ? themeIcons.forEntry(entry)
            : themeIcons.path(app.appId, "application-x-executable")
        return {
            name: friendly,
            appId: app.appId,
            icon: iconSource,
            pids: app.pids
        }
    })

    function showDialog() {
        runningApps.refresh()
        selectedIndex = 0
        confirming = null
        open = true
    }

    function dismiss() {
        confirming = null
        open = false
    }

    // Asks first: a force quit loses unsaved work, so neither Return nor a
    // double click may do it straight away.
    function forceQuitSelected() {
        if (selectedIndex < 0 || selectedIndex >= listedApps.length) {
            return
        }
        confirming = listedApps[selectedIndex]
    }

    function confirmForceQuit() {
        if (confirming !== null) {
            runningApps.forceQuit(confirming.pids)
        }
        confirming = null
    }

    Connections {
        target: runningApps
        function onAppsChanged() {
            const count = runningApps.apps.length
            if (count === 0) {
                overlay.selectedIndex = -1
            } else if (overlay.selectedIndex < 0 || overlay.selectedIndex >= count) {
                overlay.selectedIndex = 0
            }
        }
    }

    readonly property int toplevelCount: ToplevelManager.toplevels.values.length
    onToplevelCountChanged: {
        if (open) {
            runningApps.refresh()
        }
    }

    visible: open && keepShown.canShow
    KeepShown {
        id: keepShown
        target: overlay
    }

    anchors {
        left: true
        right: true
        top: true
        bottom: true
    }
    exclusionMode: ExclusionMode.Ignore
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: WlrKeyboardFocus.Exclusive
    color: "transparent"

    Item {
        id: box
        width: 360
        height: overlay.titleBarHeight + content.height
        x: Math.floor((overlay.width - width) / 2)
        y: Math.round(overlay.panelHeight
                      + (overlay.height - overlay.panelHeight - height) * (overlay.looks.top_share ?? 0.35))

        focus: overlay.open
        Keys.onEscapePressed: {
            if (overlay.confirming !== null) {
                overlay.confirming = null
            } else {
                overlay.dismiss()
            }
        }
        Keys.onReturnPressed: overlay.confirming !== null ? overlay.confirmForceQuit() : overlay.forceQuitSelected()
        Keys.onEnterPressed: overlay.confirming !== null ? overlay.confirmForceQuit() : overlay.forceQuitSelected()
        Keys.onUpPressed: {
            if (overlay.confirming === null && overlay.listedApps.length > 0) {
                overlay.selectedIndex = Math.max(0, overlay.selectedIndex - 1)
            }
        }
        Keys.onDownPressed: {
            if (overlay.confirming === null && overlay.listedApps.length > 0) {
                overlay.selectedIndex = Math.min(overlay.listedApps.length - 1, overlay.selectedIndex + 1)
            }
        }

        RectangularShadow {
            visible: overlay.frame.shadow !== undefined
            anchors.fill: parent
            radius: overlay.frame.frame.corner_radius ?? 0
            color: ThemeValues.color(overlay.frame.shadow?.color)
            blur: overlay.frame.shadow?.blur_radius ?? 0
            offset: Qt.vector2d(overlay.frame.shadow?.offset[0] ?? 0, overlay.frame.shadow?.offset[1] ?? 0)
        }

        Item {
            id: inside
            anchors.fill: parent
            layer.enabled: true
            layer.effect: MultiEffect {
                maskEnabled: true
                maskSource: cornerShape
            }

            Fill {
                anchors.fill: parent
                fill: ThemeValues.asFill(overlay.looks.background, "#f0f0f0")
                themeDirectory: overlay.themeDirectory
            }

            Item {
                visible: overlay.titleBarHeight > 0
                width: parent.width
                height: overlay.titleBarHeight

                Fill {
                    anchors.fill: parent
                    fill: overlay.frame.titlebar.background
                    themeDirectory: overlay.themeDirectory
                }
                Text {
                    anchors.centerIn: parent
                    text: overlay.words.title ?? "Force Quit Applications"
                    color: ThemeValues.color(overlay.looks.text_color ?? "#000000")
                    font.family: overlay.theme.fonts.dialog_title.family
                    font.pixelSize: overlay.theme.fonts.dialog_title.size
                    font.bold: true
                }
                Column {
                    anchors.bottom: parent.bottom
                    Repeater {
                        model: overlay.frame.titlebar.separator ?? []
                        Rectangle {
                            required property string modelData
                            width: inside.width
                            height: 1
                            color: ThemeValues.color(modelData)
                        }
                    }
                }
            }

            Item {
                id: content
                y: overlay.titleBarHeight
                width: parent.width
                height: buttons.y + buttons.height + overlay.buttonInset[1]

                Text {
                    id: prompt
                    x: 18
                    y: 14
                    width: content.width - 36
                    wrapMode: Text.WordWrap
                    text: overlay.words.prompt ?? "If an app doesn’t respond for a while, select its name and click Force Quit."
                    color: ThemeValues.color(overlay.looks.text_color ?? "#000000")
                    font.family: overlay.theme.fonts.dialog_text.family
                    font.pixelSize: overlay.theme.fonts.dialog_text.size
                }

                Rectangle {
                    id: listWell
                    x: 18
                    y: prompt.y + prompt.height + 12
                    width: content.width - 36
                    height: 220
                    color: overlay.listBackground
                    border.width: 1
                    border.color: Qt.rgba(overlay.listText.r, overlay.listText.g, overlay.listText.b, 0.25)

                    ListView {
                        id: appView
                        anchors.fill: parent
                        anchors.margins: 1
                        clip: true
                        model: overlay.listedApps
                        currentIndex: overlay.selectedIndex

                        delegate: Rectangle {
                            id: appRow
                            required property var modelData
                            required property int index
                            readonly property bool chosen: index === overlay.selectedIndex
                            width: appView.width
                            height: 28
                            color: chosen ? overlay.listSelection : "transparent"

                            Image {
                                x: 8
                                anchors.verticalCenter: parent.verticalCenter
                                width: 18
                                height: 18
                                sourceSize: Qt.size(Math.ceil(width * Screen.devicePixelRatio),
                                                    Math.ceil(height * Screen.devicePixelRatio))
                                source: appRow.modelData.icon
                            }
                            Text {
                                x: 34
                                width: parent.width - 42
                                anchors.verticalCenter: parent.verticalCenter
                                elide: Text.ElideRight
                                text: appRow.modelData.name
                                color: appRow.chosen ? overlay.listSelectionText : overlay.listText
                                font.family: overlay.theme.fonts.interface.family
                                font.pixelSize: overlay.theme.fonts.interface.size
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: overlay.selectedIndex = appRow.index
                                onDoubleClicked: {
                                    overlay.selectedIndex = appRow.index
                                    overlay.forceQuitSelected()
                                }
                            }
                        }
                    }

                    Text {
                        visible: overlay.listedApps.length === 0
                        anchors.centerIn: parent
                        text: overlay.words.none ?? "No open applications."
                        color: Qt.rgba(overlay.listText.r, overlay.listText.g, overlay.listText.b, 0.5)
                        font.family: overlay.theme.fonts.interface.family
                        font.pixelSize: overlay.theme.fonts.interface.size
                    }
                }

                // The question asked before a force quit, over the list.
                Rectangle {
                    visible: overlay.confirming !== null
                    anchors.fill: parent
                    color: ThemeValues.color(overlay.looks.background ?? "#f0f0f0")

                    MouseArea {
                        anchors.fill: parent
                    }
                    Column {
                        x: 18
                        width: parent.width - 36
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.verticalCenterOffset: -24
                        spacing: 8

                        Text {
                            width: parent.width
                            wrapMode: Text.WordWrap
                            horizontalAlignment: Text.AlignHCenter
                            text: (overlay.words.confirm ?? "Do you want to force “%1” to quit?")
                                .arg(overlay.confirming?.name ?? "")
                            color: ThemeValues.color(overlay.looks.text_color ?? "#000000")
                            font.family: overlay.theme.fonts.dialog_title.family
                            font.pixelSize: overlay.theme.fonts.dialog_title.size
                            font.bold: true
                        }
                        Text {
                            width: parent.width
                            wrapMode: Text.WordWrap
                            horizontalAlignment: Text.AlignHCenter
                            text: overlay.words.confirm_detail ?? "You will lose any unsaved changes."
                            color: ThemeValues.color(overlay.looks.text_color ?? "#000000")
                            font.family: overlay.theme.fonts.dialog_text.family
                            font.pixelSize: overlay.theme.fonts.dialog_text.size
                        }
                    }
                }

                Row {
                    id: buttons
                    y: listWell.y + listWell.height + 14
                    x: content.width - overlay.buttonInset[0] - width
                    spacing: overlay.looks.button_spacing ?? 6

                    readonly property real buttonWidth: Math.max(cancelButton.wantedWidth, quitButton.wantedWidth)

                    PushButton {
                        id: cancelButton
                        looks: overlay.looks
                        fonts: overlay.theme.fonts
                        themeDirectory: overlay.themeDirectory
                        width: buttons.buttonWidth
                        text: overlay.confirming !== null ? (overlay.words.cancel ?? "Cancel")
                                                          : (overlay.words.close ?? "Close")
                        onClicked: overlay.confirming !== null ? overlay.confirming = null : overlay.dismiss()
                    }
                    PushButton {
                        id: quitButton
                        looks: overlay.looks
                        fonts: overlay.theme.fonts
                        themeDirectory: overlay.themeDirectory
                        width: buttons.buttonWidth
                        isDefault: true
                        enabled: overlay.selectedIndex >= 0 && overlay.selectedIndex < overlay.listedApps.length
                        text: overlay.words.force_quit ?? "Force Quit"
                        onClicked: overlay.confirming !== null ? overlay.confirmForceQuit() : overlay.forceQuitSelected()
                    }
                }
            }
        }

        Rectangle {
            id: cornerShape
            anchors.fill: parent
            visible: false
            layer.enabled: true
            radius: overlay.frame.frame.corner_radius ?? 0
        }
    }
}
