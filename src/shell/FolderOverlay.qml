// A clear full-screen window above everything that shows an open folder's
// grid or fan. A press outside it, or Escape, closes it; a grid takes the
// other keys (FolderGrid.handleKey).

import QtQuick
import Quickshell
import Quickshell.Wayland
import "ThemeValues.js" as ThemeValues

PanelWindow {
    id: overlay

    required property var settings
    required property var plainBoxLooks

    property bool open: false
    // "grid" or "fan".
    property string view: "grid"
    property string title: ""
    property var entries: []
    property string openLabel: ""
    property string moreLabel: "%1"
    property var sharedIcons: null
    property var resolveDragPath: null
    property bool draggingOut: false

    // Keep grid and fan entries independent so switching between a grid stack
    // and a fan stack never tears down or rebuilds the inactive view.
    property var gridEntries: []
    property string gridTitle: ""
    property string gridOpenLabel: ""
    property var fanEntries: []
    property string fanOpenLabel: ""
    property string fanMoreLabel: "%1"

    function syncActiveView() {
        if (!open) {
            return
        }
        if (view === "grid") {
            if (gridEntries !== entries) {
                gridEntries = entries
            }
            gridTitle = title
            gridOpenLabel = openLabel
        } else if (view === "fan") {
            if (fanEntries !== entries) {
                fanEntries = entries
            }
            fanOpenLabel = openLabel
            fanMoreLabel = moreLabel
        }
    }
    onEntriesChanged: syncActiveView()
    onViewChanged: syncActiveView()
    onTitleChanged: if (open && view === "grid") gridTitle = title
    onOpenLabelChanged: syncActiveView()
    onMoreLabelChanged: if (open && view === "fan") fanMoreLabel = moreLabel

    // The middle of the folder tile's top edge, on the screen.
    property real anchorX: 0
    property real anchorY: 0
    // How much of the screen's height the dock takes while resting.
    property real dockThickness: 0

    signal fileChosen(string path)
    signal folderChosen()
    signal dismissed()

    // [animation.dock_folder] for a grid, { kind: "none" | "fade" | "grow",
    // duration_ms, close_duration_ms }; [animation.dock_folder_fan] for a
    // fan, { kind: "none" | "rise", ... }.
    readonly property var motions: settings.theme.animation ?? ({})
    readonly property var motion:
        (view === "fan" ? motions.dock_folder_fan : motions.dock_folder) ?? ({ kind: "none" })
    readonly property int rawOpenDuration: motion.kind === "none" ? 0 : (motion.duration_ms ?? 210)
    readonly property int rawCloseDuration: motion.kind === "none" ? 0
                                            : (motion.close_duration_ms ?? rawOpenDuration)
    readonly property int openDuration: {
        if (motion.kind === "none" || motion.curve !== undefined) {
            return rawOpenDuration
        }
        return view === "fan" ? Math.min(rawOpenDuration, 210) : Math.max(rawOpenDuration, 380)
    }
    readonly property int closeDuration: {
        if (motion.kind === "none" || motion.curve !== undefined) {
            return rawCloseDuration
        }
        return view === "fan" ? Math.min(rawCloseDuration, 150) : Math.max(rawCloseDuration, 260)
    }
    property real shown: open ? 1 : 0
    onOpenChanged: {
        if (open) {
            draggingOut = false
            syncActiveView()
            if (view === "grid") {
                grid.reset()
                gridKeys.forceActiveFocus()
            }
        } else {
            warmUp()
        }
    }
    Behavior on shown {
        NumberAnimation {
            duration: overlay.open ? overlay.openDuration : overlay.closeDuration
            easing.type: ThemeValues.easing(
                overlay.open
                    ? (overlay.motion.curve ?? (overlay.view === "fan" ? "ease-out-quart" : "ease-out-cubic"))
                    : (overlay.motion.close_curve ?? "ease-in-cubic"))
        }
    }

    // Once created (by warmUp() on hover or the first click), keep this empty,
    // unblurred, click-through overlay surface alive for the session so stacks
    // don't hit a cold-open delay again after sitting idle for a minute.
    // The blurred FolderGrid lives in gridWindow below, which unmaps as soon
    // as it closes.
    readonly property bool showing: open || shown > 0
    visible: (showing || keptMade) && keepShown.canShow
    KeepShown {
        id: keepShown
        target: overlay
    }
    property bool keptMade: false
    function warmUp() {
        keptMade = true
    }
    mask: Region {
        item: overlay.showing ? pressesOutside : null

        Region {
            x: gridWindow.margins.left
            y: gridWindow.margins.top
            width: overlay.showing && overlay.view === "grid" ? gridWindow.width : 0
            height: overlay.showing && overlay.view === "grid" ? gridWindow.height : 0
            intersection: Intersection.Subtract
        }
    }

    anchors {
        left: true
        right: true
        top: true
        bottom: true
    }
    // Cover panels and docks too, so that positions in this window are
    // positions on the screen.
    exclusionMode: ExclusionMode.Ignore
    // Waiting empty, on the top layer, which the compositor leaves out under
    // a fullscreen window (a film, a game) instead of drawing it over every
    // frame.
    WlrLayershell.layer: showing ? WlrLayer.Overlay : WlrLayer.Top
    // The keys, while open as a fan, as a menu takes them; released while dragging out.
    WlrLayershell.keyboardFocus: open && view !== "grid" && !draggingOut
        ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None
    color: "transparent"

    MouseArea {
        id: pressesOutside
        visible: !overlay.draggingOut
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onPressed: overlay.dismissed()
    }

    Item {
        focus: overlay.open && overlay.view !== "grid"
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Escape) {
                overlay.dismissed()
                event.accepted = true
            }
        }
    }

    FolderFan {
        visible: overlay.view === "fan"
        settings: overlay.settings
        sharedIcons: overlay.sharedIcons
        entries: overlay.fanEntries
        openLabel: overlay.fanOpenLabel
        moreLabel: overlay.fanMoreLabel
        resolveDragPath: overlay.resolveDragPath
        freeHeight: Math.max(200, overlay.anchorY - (overlay.settings.theme.panel?.height ?? 0) - 24)
        freeWidth: overlay.width
        anchorScreenX: overlay.anchorX
        x: overlay.anchorX
        y: overlay.anchorY
        shown: overlay.shown
        opacity: overlay.draggingOut ? 0 : 1

        onFileChosen: path => overlay.fileChosen(path)
        onFolderChosen: overlay.folderChosen()
        onDragStarted: overlay.draggingOut = true
        onDragFinished: {
            overlay.draggingOut = false
            overlay.dismissed()
        }
    }

    PanelWindow {
        id: gridWindow
        screen: overlay.screen
        WlrLayershell.namespace: "desktop-folder"
        WlrLayershell.layer: WlrLayer.Overlay
        WlrLayershell.keyboardFocus: overlay.open && overlay.view === "grid" && !overlay.draggingOut
            ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None
        visible: overlay.showing && overlay.view === "grid" && gridKeepShown.canShow
        mask: Region {
            item: overlay.draggingOut ? null : gridPressesOutside
        }
        KeepShown {
            id: gridKeepShown
            target: gridWindow
        }
        exclusionMode: ExclusionMode.Ignore
        color: "transparent"
        anchors {
            left: true
            top: true
        }

        readonly property int pad: 36
        readonly property real screenW: Math.max(1, overlay.screen?.width ?? overlay.width)
        readonly property real screenH: Math.max(1, overlay.screen?.height ?? overlay.height)
        readonly property var boxLooks: grid.looks.box ?? overlay.plainBoxLooks
        readonly property real pointerLength: boxLooks.pointer_height ?? boxLooks.pointer?.height ?? 0
        // Centred on the tip but kept off the screen's sides.
        readonly property real sideRoom: grid.looks.screen_margin ?? 16
        readonly property real tipY: overlay.anchorY - (boxLooks.tile_gap ?? overlay.plainBoxLooks.tile_gap ?? 4)
        readonly property real gridScreenX: Math.round(Math.max(sideRoom, Math.min(screenW - sideRoom - grid.width,
                                                                                 overlay.anchorX - grid.width / 2)))
        readonly property real gridScreenY: Math.round(tipY - pointerLength - grid.height)

        margins.left: Math.max(0, gridScreenX - pad)
        margins.top: Math.max(0, gridScreenY - pad)
        implicitWidth: Math.min(screenW - margins.left,
                                Math.max(1, Math.ceil(grid.width) + (gridScreenX - margins.left) + pad))
        implicitHeight: Math.min(screenH - margins.top,
                                 Math.max(1, Math.ceil(grid.height + pointerLength) + (gridScreenY - margins.top) + pad))

        onVisibleChanged: {
            if (visible && overlay.open && overlay.view === "grid") {
                gridKeys.forceActiveFocus()
            }
        }

        MouseArea {
            id: gridPressesOutside
            visible: !overlay.draggingOut
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onPressed: overlay.dismissed()
        }

        Item {
            id: gridKeys
            focus: overlay.open && overlay.view === "grid"
            Keys.onPressed: event => {
                if (event.key === Qt.Key_Escape) {
                    overlay.dismissed()
                } else if (!grid.handleKey(event)) {
                    return
                }
                event.accepted = true
            }
        }

        FolderGrid {
            id: grid
            visible: true
            settings: overlay.settings
            sharedIcons: overlay.sharedIcons
            plainBoxLooks: overlay.plainBoxLooks
            title: overlay.gridTitle
            entries: overlay.gridEntries
            openLabel: overlay.gridOpenLabel
            resolveDragPath: overlay.resolveDragPath

            x: gridWindow.gridScreenX - gridWindow.margins.left
            y: gridWindow.gridScreenY - gridWindow.margins.top
            freeWidth: gridWindow.screenW
            freeHeight: gridWindow.screenH - overlay.dockThickness - (overlay.settings.theme.panel?.height ?? 0)
            pointerX: overlay.anchorX - gridWindow.gridScreenX

            opacity: overlay.draggingOut ? 0 : overlay.shown
            transform: Scale {
                origin.x: grid.pointerX
                origin.y: grid.height + gridWindow.pointerLength
                xScale: overlay.motion.kind === "grow" ? overlay.shown : 1
                yScale: xScale
            }

            onFileChosen: path => overlay.fileChosen(path)
            onFolderChosen: overlay.folderChosen()
            onDragStarted: overlay.draggingOut = true
            onDragFinished: {
                overlay.draggingOut = false
                overlay.dismissed()
            }
        }
    }
}
