// The panel: a bar along one edge of the screen. Its looks come from the
// theme's [panel] table and [fonts].panel, its contents and position from
// the config's [panel] table.

import QtQuick
import Quickshell
import Quickshell.Wayland
import Shell.Native
import "ThemeValues.js" as ThemeValues

PanelWindow {
    id: panel

    // Lets the compositor tell this surface apart (to keep it still while
    // desktops slide, say).
    WlrLayershell.namespace: "desktop-panel"

    required property var settings
    property var confirmDialog: null
    property var outputVolume: null
    // The shell's root, which items can ask to `run(action)`.
    property var shell: null
    property var extensions: null
    // The shell's Features: an item of one that is off is left out; may be null.
    property var features: null
    // The shell's UserChoices, for what the user changes from the panel; may be null.
    property var choices: null
    property bool isActiveDisplay: true
    // A panel end's items: the config's, with extensions' items added on the
    // inner side; an item the config lists itself stays where it is.
    // Items the person hid in the settings (Dock & Menu Bar) are left out.
    readonly property var hiddenItems:
        (choices?.value("panel", "hidden") ?? layout.hidden ?? []).concat(features?.missingPanelItems ?? [])
    function itemsAt(end) {
        const listed = (layout[end] ?? []).filter(name => !hiddenItems.includes(name))
        const added = (extensions?.panelItems(end) ?? []).filter(name => !listed.includes(name))
        return end === "right" ? added.concat(listed) : listed.concat(added)
    }
    // The native ApplicationMenu for the "menus" item; null for no menus.
    property var applicationMenu: null

    readonly property var looks: settings.theme.panel
    readonly property var font: settings.theme.fonts.panel
    readonly property var layout: settings.config.panel
    readonly property string themeDirectory: settings.theme_directory

    // One-pixel lines along the panel's inner edge (panel.separator).
    readonly property var separatorColors: looks.separator ?? []

    // One-pixel lines along the outer edge, over the fill (panel.highlight).
    readonly property var highlightColors: looks.highlight ?? []

    readonly property bool atBottom: layout.position === "bottom"

    anchors {
        top: !panel.atBottom
        bottom: panel.atBottom
        left: true
        right: true
    }
    implicitHeight: looks.height

    color: "transparent"

    visible: keepShown.canShow
    KeepShown {
        id: keepShown
        target: panel
    }

    // Hides the panel's contents and input but keeps its reserved strip, so
    // windows do not move (for full-screen overlays such as the app grid).
    property bool concealed: false
    contentItem.opacity: concealed ? 0 : 1
    Region {
        id: nothing
    }
    Region {
        id: edgeOnly
        x: 0
        y: panel.atBottom ? panel.height - screenEdge.rows : 0
        width: panel.width
        height: screenEdge.rows
    }
    Region {
        id: panelOnly
        x: 0
        y: 0
        width: panel.width
        height: panel.height
    }
    mask: concealed ? nothing : (sunk > 0 ? edgeOnly : panelOnly)

    // --- Over a full-screen window ---------------------------------------------
    // The panel waits beyond the screen's edge until the pointer reaches it.
    // Its reserved strip stays: a change of it makes the compositor fit the
    // windows anew, which takes them out of full screen.

    property var fullScreen: null
    readonly property bool overWindow: fullScreen?.edgesReveal ?? false

    Desktops {
        id: desktops
        screenName: panel.screen?.name ?? ""
        onChanged: {
            panel.updateFullscreenLatch()
            panel.syncFullscreenTitlebar()
        }
    }

    readonly property bool allowEdgeReveal:
        fullScreen?.active ? (fullScreen?.edgesReveal ?? false)
        : (choices?.value("desktops", "full_screen_edges") ?? settings.config.desktops?.full_screen_edges ?? true)
    readonly property bool anyActiveFullscreen: ToplevelManager.toplevels.values.some(window =>
        window.fullscreen && window.activated
        && (window.screens.length === 0 || window.screens.some(s => s.name === panel.screen?.name)))
    property var latchedFullscreenWindow: null
    function updateFullscreenLatch() {
        const found = ToplevelManager.toplevels.values.find(window =>
            window.fullscreen && window.activated
            && (window.screens.length === 0 || window.screens.some(s => s.name === panel.screen?.name))) ?? null
        if (found !== null) {
            latchedFullscreenWindow = found
        } else if (latchedFullscreenWindow !== null) {
            const keep = (panel.menuShowing || panel.openTitle !== null)
                && ToplevelManager.toplevels.values.includes(latchedFullscreenWindow)
                && latchedFullscreenWindow.fullscreen
            if (!keep) {
                latchedFullscreenWindow = null
            }
        }
    }
    onAnyActiveFullscreenChanged: updateFullscreenLatch()

    readonly property bool hidesInFullscreen:
        allowEdgeReveal && (desktops.currentHasFullscreen || overWindow || latchedFullscreenWindow !== null)
    readonly property bool inOverlay: hidesInFullscreen
    WlrLayershell.layer: inOverlay ? WlrLayer.Overlay : WlrLayer.Top

    readonly property var hideMotion: (settings.theme.animation ?? ({})).dock_hide ?? ({})
    readonly property bool anyTitleHovered: titles.some(t => t.hovered)
    readonly property bool keptInView: !hidesInFullscreen
        || (!concealed && (panelHover.hovered || anyTitleHovered || atScreenEdge.hovered
            || edgeMouse.containsMouse || desktops.titlebarHovered || menuShowing || openTitle !== null))
    property bool inView: !hidesInFullscreen
    onVisibleChanged: {
        if (visible && hidesInFullscreen) {
            comingOrGoing.stop()
            inView = false
            syncFullscreenTitlebar()
        }
    }
    onHidesInFullscreenChanged: {
        comingOrGoing.stop()
        if (hidesInFullscreen) {
            closeMenu()
            inView = false
        } else {
            inView = true
        }
        syncFullscreenTitlebar()
    }
    onKeptInViewChanged: {
        if (!hidesInFullscreen) {
            comingOrGoing.stop()
            inView = true
            return
        }
        comingOrGoing.interval = keptInView
            ? (hideMotion.show_delay_ms ?? 140)
            : (hideMotion.hide_delay_ms ?? 280)
        comingOrGoing.restart()
    }
    Timer {
        id: comingOrGoing
        onTriggered: panel.inView = panel.keptInView
    }
    onInViewChanged: syncFullscreenTitlebar()
    onConcealedChanged: {
        if (concealed && hidesInFullscreen) {
            comingOrGoing.stop()
            inView = false
        }
        syncFullscreenTitlebar()
    }
    onHeightChanged: syncFullscreenTitlebar()
    onAtBottomChanged: syncFullscreenTitlebar()
    onMenuShowingChanged: updateFullscreenLatch()

    property string lastFullscreenBarState: ""
    function syncFullscreenTitlebar() {
        const screenName = panel.screen?.name ?? ""
        const wanted = panel.hidesInFullscreen && panel.inView && !panel.concealed
        const barHeight = panel.atBottom ? 0 : panel.height
        const dur = panel.hideMotion.duration_ms ?? 220
        const curve = panel.hideMotion.curve ?? "ease-in-out"
        const key = `${screenName}|${wanted}|${barHeight}|${dur}|${curve}`
        if (key === lastFullscreenBarState) {
            return
        }
        lastFullscreenBarState = key
        desktops.setFullscreenBar(screenName, wanted, barHeight, dur, curve)
    }

    // 0 in view, 1 beyond the edge.
    property real sunk: inView ? 0 : 1
    Behavior on sunk {
        NumberAnimation {
            duration: panel.hideMotion.duration_ms ?? 220
            easing.type: ThemeValues.easing(panel.hideMotion.curve ?? "ease-in-out")
        }
    }

    Item {
        id: screenEdge
        readonly property real rows: 4
        visible: panel.hidesInFullscreen && !panel.concealed
        width: parent.width
        height: rows
        y: panel.atBottom ? parent.height - rows : 0

        Rectangle {
            anchors.fill: parent
            color: "#01000000"
        }
        HoverHandler {
            id: atScreenEdge
        }
        MouseArea {
            id: edgeMouse
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.NoButton
        }
    }

    Item {
        id: panelArea
        x: 0
        y: panel.atBottom ? panel.sunk * panel.height : -panel.sunk * panel.height
        width: parent.width
        height: parent.height
        z: 1
        HoverHandler {
            id: panelHover
        }

        // A translucent bar is meant for the desktop's picture; over a window its
        // text would show through.
        Rectangle {
            anchors.fill: background
            visible: panel.hidesInFullscreen
            color: ThemeValues.color(panel.looks.text_color).hslLightness < 0.5 ? "#d6d6d6" : "#1c1c1c"
        }

        Fill {
            id: background
            fill: panel.translucentMenuBar
                  ? (panel.looks.background_translucent ?? panel.looks.background) : panel.looks.background
            opacity: panel.translucentMenuBar
                     ? Math.max(0, Math.min(1, panel.choices?.value("blur", "panel_opacity")
                        ?? panel.settings.theme.blur?.panel_opacity ?? 1)) : 1
            themeDirectory: panel.themeDirectory
            anchors {
                left: parent.left
                right: parent.right
                top: panel.atBottom ? separator.bottom : parent.top
                bottom: panel.atBottom ? parent.bottom : separator.top
            }
        }

        Column {
            id: separator
            anchors {
                left: parent.left
                right: parent.right
                top: panel.atBottom ? parent.top : undefined
                bottom: panel.atBottom ? undefined : parent.bottom
            }

            Repeater {
                // Listed from the line next to the desktop; reversed for a top panel,
                // since a column fills downwards.
                model: panel.atBottom ? panel.separatorColors
                                      : panel.separatorColors.slice().reverse()
                Rectangle {
                    required property string modelData
                    width: separator.width
                    height: 1
                    color: ThemeValues.color(modelData)
                }
            }
        }

        Column {
            id: highlight
            anchors {
                left: parent.left
                right: parent.right
                top: panel.atBottom ? undefined : parent.top
                bottom: panel.atBottom ? parent.bottom : undefined
            }

            Repeater {
                // Listed from the screen's edge; reversed for a bottom panel.
                model: panel.atBottom ? panel.highlightColors.slice().reverse()
                                      : panel.highlightColors
                Rectangle {
                    required property string modelData
                    width: highlight.width
                    height: 1
                    color: ThemeValues.color(modelData)
                }
            }
        }

        PanelItems {
            anchors {
                left: parent.left
                leftMargin: panel.looks.edge_padding
                top: background.top
                bottom: background.bottom
            }
            names: panel.itemsAt("left")
            panel: panel
            opacity: (panel.isActiveDisplay || panel.menuShowing || panel.openTitle !== null) ? 1.0 : 0.45
            Behavior on opacity { NumberAnimation { duration: 120 } }
        }

        PanelItems {
            anchors {
                right: parent.right
                rightMargin: leave.active ? leave.width + 6 : panel.looks.edge_padding
                top: background.top
                bottom: background.bottom
            }
            names: panel.itemsAt("right")
            panel: panel
            opacity: (panel.isActiveDisplay || panel.menuShowing || panel.openTitle !== null) ? 1.0 : 0.45
            Behavior on opacity { NumberAnimation { duration: 120 } }
        }

        Loader {
            id: leave
            active: panel.overWindow && (panel.looks.leave_full_screen_button ?? true)
            anchors {
                right: parent.right
                top: background.top
                bottom: background.bottom
            }
            sourceComponent: LeaveFullScreen {
                bar: panel
                application: panel.fullScreen.application
            }
        }
    }

    readonly property bool translucentMenuBar:
        choices?.value("panel", "translucent_menu_bar") ?? layout.translucent_menu_bar ?? false

    Loader {
        active: panel.looks.shadow !== undefined
        sourceComponent: PanelShadow {
            screen: panel.screen
            forPanel: panel
        }
    }

    // --- Menus opened from titles ----------------------------------------------

    // The PanelTitle whose menu is open, or null.
    property var openTitle: null

    // The title whose menu is showing: the open one, or the last one while
    // its menu fades out. It stays lit until then, as the menu bar's titles
    // do on a Mac.
    property var shownTitle: null
    onOpenTitleChanged: {
        if (openTitle !== null) {
            shownTitle = openTitle
        }
        updateFullscreenLatch()
    }
    readonly property bool menuShowing: titleMenu.visible

    // A menu belongs to the window active when it opened; close it when that changes.
    Connections {
        target: ToplevelManager
        function onActiveToplevelChanged() {
            panel.closeMenu()
            panel.updateFullscreenLatch()
            panel.syncFullscreenTitlebar()
        }
    }

    // Runs a config menu entry: one of the shell's actions (`action`, such as
    // "lock"), or its command, asking first if it has a `confirm` table.
    function runEntry(entry) {
        if (entry.action !== undefined) {
            panel.shell?.run(entry.action)
        } else if (confirmDialog !== null) {
            confirmDialog.run(entry)
        } else {
            Quickshell.execDetached(entry.command)
        }
    }

    function openMenu(title) {
        title.opening()
        openTitle = title
    }

    function closeMenu() {
        openTitle = null
    }

    // Registered by each PanelTitle, for moving between menus by key.
    property var titles: []
    function registerTitle(title) {
        titles = titles.concat([title])
    }
    function forgetTitle(title) {
        titles = titles.filter(other => other !== title)
    }

    // Opens the next (1) or previous (-1) title's menu, wrapping at the ends.
    function openNeighbour(direction) {
        if (openTitle === null) {
            return
        }
        // Only among titles at the same end, so the keys never wander from the
        // menus onto the status items.
        const withMenus = titles
            .filter(title => title.itemRow === openTitle.itemRow)
            .filter(title => title.visible && title.width > 0 && title.opensMenu)
            .sort((first, second) => first.mapToItem(null, 0, 0).x - second.mapToItem(null, 0, 0).x)
        const now = withMenus.indexOf(openTitle)
        if (now < 0 || withMenus.length < 2) {
            return
        }
        openMenu(withMenus[(now + direction + withMenus.length) % withMenus.length])
    }

    // A press on a title keeps the pointer until it is released, and may
    // drag on, as on a Mac: across the titles it opens theirs, and in the
    // open menu it marks the item under it, which the release chooses. A
    // press that closed a menu drags nothing. Points are in the panel
    // window's coordinates.
    function dragTo(point) {
        if (openTitle === null) {
            return
        }
        const over = titleAt(point)
        if (over !== undefined) {
            if (over !== openTitle) {
                openMenu(over)
            }
            return
        }
        const onScreen = screenPoint(point)
        titleMenu.markAt(onScreen.x, onScreen.y)
    }

    function releaseAt(point) {
        if (openTitle !== null) {
            const onScreen = screenPoint(point)
            // Outside the bar: below it, or above it for a bar at the bottom.
            if (!titleMenu.chooseAt(onScreen.x, onScreen.y) && (point.y > panel.height || point.y < 0)) {
                closeMenu(titleMenu)
            }
        }
    }

    // The title with a menu or panel whose box (as wide as its press area) holds the point.
    function titleAt(point) {
        if (point.y < 0 || point.y >= panel.height) {
            return undefined
        }
        return titles.find(title => {
            if (!title.visible || !title.opensMenu) {
                return false
            }
            const local = title.mapFromItem(null, point.x, point.y)
            return local.x >= -title.boxOverhang && local.x < title.width + title.boxOverhang
        })
    }

    // From the panel window to the screen, which the menu's window covers.
    function screenPoint(point) {
        return Qt.point(point.x, panel.atBottom ? point.y + screen.height - panel.height : point.y)
    }

    function toggleMenu(title) {
        if (openTitle === title) {
            closeMenu()
        } else {
            openMenu(title)
        }
    }

    MenuOverlay {
        id: titleMenu
        screen: panel.screen
        settings: panel.settings
        open: panel.openTitle !== null
        items: panel.openTitle?.menuItems ?? []
        // The shown title's, so that it stays while it fades.
        popover: panel.shownTitle?.popover ?? null

        // Hangs from the panel's inner edge, aligned with the title's box.
        menuX: panel.shownTitle ? panel.shownTitle.mapToItem(null, 0, 0).x - panel.shownTitle.boxOverhang : 0
        menuY: panel.atBottom ? screen.height - panel.height - menuHeight : panel.height
        squareTop: !panel.atBottom

        // The panel stays reachable, so hovering another title switches menus.
        passX: 0
        passY: panel.atBottom ? screen.height - panel.height : 0
        passWidth: panel.width
        passHeight: panel.height

        onChosen: id => {
            const title = panel.openTitle
            panel.closeMenu()
            title.chosen(id)
        }
        onSubmenuWanted: id => panel.applicationMenu?.aboutToShow(id)
        onDismissed: panel.closeMenu()
        onSlid: (id, value) => panel.openTitle?.slid(id, value)
        onNeighbourWanted: direction => panel.openNeighbour(direction)
    }
}
