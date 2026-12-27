// The shell's push button in this window's looks.

import "../../../shell" as Shell

Shell.PushButton {
    required property var window

    looks: window.buttonLooks
    fonts: window.fonts
    themeDirectory: window.themeDirectory
    width: wantedWidth
    // Themes draw a disabled button for few places.
    opacity: enabled || looks.button_disabled !== undefined ? 1 : 0.45
}
