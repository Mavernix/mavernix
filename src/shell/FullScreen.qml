// Whether a full-screen window fills this screen now, and what the shell
// does about it. The compositor puts such a window above the top layer, so
// whatever is to be seen over it has to move to the overlay layer.

import QtQuick
import Quickshell.Wayland

QtObject {
    id: fullScreen

    required property var settings
    required property var choices
    property var screen: null

    readonly property var application: ToplevelManager.toplevels.values.find(window =>
        window.fullscreen && window.activated && window.screens.some(on => on.name === screen?.name)) ?? null
    readonly property bool active: application !== null

    // Whether the menu bar and the dock come out over the window when the
    // pointer reaches their edge. Never over a game, whose pointer goes there
    // all the time.
    readonly property bool edgesReveal: active && !isGame(application.appId)
        && (choices.value("desktops", "full_screen_edges") ?? settings.config.desktops?.full_screen_edges ?? true)

    // [game_keys] games: app IDs, in which * stands for anything.
    function isGame(appId) {
        return (settings.config.game_keys?.games ?? []).some(pattern => {
            const parts = pattern.split("*").map(part => part.replace(/[.+?^${}()|[\]\\]/g, "\\$&"))
            return new RegExp("^" + parts.join(".*") + "$", "i").test(appId ?? "")
        })
    }
}
