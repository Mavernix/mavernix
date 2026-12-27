// The Notification Center's "list": a panel at the screen's side, grouped by
// program, holding those whose banners went unanswered. `toggle()` opens and
// closes it; Banners.qml keeps the notifications, NotificationEntries.qml draws
// them. Theme:
// [notifications.list], [animation.notification_list]; wording: the
// config's [notifications].
//
// It comes in one of two ways. With "slide", the list slides in over the
// desktop. With "push", it lies still at the screen's edge and the desktop
// slides off it, as on OS X 10.9: the compositor moves the desktop's picture,
// icons and windows aside (src/compositor/desktop-aside), and here the list
// is uncovered in step, while the menu bar and dock stay where they are.

import QtQuick
import Quickshell
import Quickshell.Wayland
import Shell.Native
import qs
import "../../ThemeValues.js" as ThemeValues

PanelWindow {
    id: list

    required property var settings
    required property var banners
    property var choices: null

    readonly property var theme: settings.theme
    readonly property var looks: (theme.notifications ?? ({})).list ?? ({})
    readonly property string themeDirectory: settings.theme_directory

    readonly property var motion: (theme.animation ?? ({})).notification_list ?? ({ kind: "none" })

    property bool open: false
    function toggle() {
        open = !open
    }

    readonly property bool pushes: motion.kind === "push"
    DesktopAside {
        id: desktopAside
        // A press on the desktop beside the list brings it home.
        onPressed: screenName => {
            if (screenName === list.screen.name) {
                list.open = false
            }
        }
    }
    onOpenChanged: {
        if (pushes) {
            desktopAside.move(screen.name, open ? -width : 0,
                              motion.duration_ms ?? 200, motion.curve ?? "ease-in-out")
        }
    }

    property real shown: open ? 1 : 0
    Behavior on shown {
        NumberAnimation {
            duration: list.motion.kind === "none" ? 0 : (list.motion.duration_ms ?? 200)
            easing.type: ThemeValues.easing(list.motion.curve)
        }
    }
    readonly property bool showing: shown > 0
    onShowingChanged: entries.tuckAway()
    // Another variant takes this one's place: the desktop comes home first.
    // The Do Not Disturb switch goes with the list: without it nobody could
    // turn that off.
    Component.onDestruction: {
        banners.doNotDisturb = false
        if (pushes && open) {
            desktopAside.move(screen.name, 0, 0, "linear")
        }
    }
    // Pushed aside, the desktop uncovers the list from the first frame of its
    // slide, so the list's window is kept made, drawing nothing and letting
    // the pointer through while the list is shut: made as the slide began,
    // its first frame came a tenth of a second late, and the desktop
    // uncovered the bare screen until then.
    visible: (showing || pushes) && keepShown.canShow
    KeepShown {
        id: keepShown
        target: list
    }
    mask: Region {
        item: shownPart
    }

    // Ignores reserved room (or it would end above the dock); shell.qml keeps
    // the dock in front of it while it shows.
    anchors {
        top: true
        bottom: true
        right: true
    }
    margins.top: theme.panel?.height ?? 0
    implicitWidth: looks.width ?? 300
    exclusionMode: ExclusionMode.Ignore
    WlrLayershell.namespace: "desktop-notifications"
    property var fullScreen: null
    WlrLayershell.layer: fullScreen?.active ? WlrLayer.Overlay : WlrLayer.Top
    WlrLayershell.keyboardFocus: WlrKeyboardFocus.None
    color: "transparent"

    // The part of the list in view, from its inner edge to the screen's.
    // Sliding, the whole list moves with it; pushed aside, the desktop's
    // edge uncovers a list that stays put.
    Item {
        id: shownPart
        // Whole points, as the desktop moves, so no seam opens between them.
        x: Math.round((1 - list.shown) * list.width)
        width: list.width - x
        height: parent.height
        clip: list.pushes

        Item {
            id: slab
            x: list.pushes ? -shownPart.x : 0
            width: list.width
            height: parent.height

            Fill {
                anchors.fill: parent
                fill: list.looks.background ?? ({ color: "#303030" })
                themeDirectory: list.themeDirectory
            }

            NotificationEntries {
                id: entries
                anchors.fill: parent
                settings: list.settings
                banners: list.banners
                quietSwitch: true
            }
        }

        // An optional shadow along the inner edge, colours listed from the
        // edge inwards: the desktop's own, when it slides aside.
        Row {
            Repeater {
                model: list.looks.edge_shadow ?? []
                Rectangle {
                    required property string modelData
                    width: 1
                    height: shownPart.height
                    color: ThemeValues.color(modelData)
                }
            }
        }
    }
}
