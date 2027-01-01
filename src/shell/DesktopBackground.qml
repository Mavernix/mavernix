// The desktop background: a fill (colour, gradient or picture) behind every
// window. On one screen it also shows the files of the Desktop folder.

import QtQuick
import Quickshell
import Quickshell.Wayland

PanelWindow {
    id: background

    required property var settings
    property var fill: settings.theme.desktop.background
    // The fill names a picture that cannot be read.
    signal pictureFailed()
    property bool showsFiles: false
    property bool concealed: false
    // The shell's UserChoices, which keep the order of the desktop's files.
    property var choices: null
    property var sounds: null

    WlrLayershell.layer: WlrLayer.Background
    exclusionMode: ExclusionMode.Ignore
    anchors {
        top: true
        bottom: true
        left: true
        right: true
    }

    // Always takes the keyboard on a click, files or not: the compositor then
    // leaves no window active (src/compositor/desktop-focus).
    WlrLayershell.keyboardFocus: WlrKeyboardFocus.OnDemand
    WlrLayershell.namespace: "desktop-background"

    // Shown while a picture is still loading, or if a theme gives no fill.
    color: "black"

    Fill {
        anchors.fill: parent
        fill: background.fill
        themeDirectory: background.settings.theme_directory
        onFailedChanged: {
            if (failed) {
                background.pictureFailed()
            }
        }
    }

    Loader {
        id: iconsLoader
        anchors.fill: parent
        visible: !background.concealed
        active: background.showsFiles && background.choices !== null
        sourceComponent: DesktopIcons {
            settings: background.settings
            userChoices: background.choices
            screen: background.screen
            sounds: background.sounds
        }
    }
}
