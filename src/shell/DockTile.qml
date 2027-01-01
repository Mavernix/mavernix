// One place in the dock: an application, a minimised window, a folder, a
// shell action, or a separator (drawn by the dock). Clicking an application
// raises its window or starts it, bouncing the icon while it starts.

import QtQuick
import QtQuick.Effects
import Quickshell
import Quickshell.Wayland
import Shell.Native
import "ApplicationEntry.js" as ApplicationEntry
import "ApplicationName.js" as ApplicationName
import "StartProgram.js" as StartProgram

Item {
    id: tile

    IconSource {
        id: themeIcons
        choices: tile.choices
    }

    // The shell's UserChoices, or null.
    property var choices: null
    required property var entry
    // An icon that is not the icon theme's own (0 to 1, 0 for any size) spans
    // at most this share of its square, as the theme's leave a margin.
    property real foreignIconFill: 0
    property real restingIconSize: 0
    property real maxIconSize: 0
    // For a running program that has no desktop entry: its windows' app ID.
    property string appId: ""
    property var minimizedWindow: null
    // For a tile that is neither an application nor a window.
    property string picture: ""
    property bool pictureComing: false
    property string name: ""
    property var command: []
    // Something for the shell to do on a press, e.g. "app_grid".
    property string shellAction: ""
    signal shellActionWanted(string action)
    property bool opensFolder: false
    property bool folderOpen: false
    property var custom: null
    property var dockFolders: null
    property var previewFrame: null
    signal folderWanted()

    readonly property bool isProgramFolder: opensFolder && dockFolders !== null && dockFolders.isProgramFolder(custom)
    readonly property bool showsStack: opensFolder && dockFolders !== null && dockFolders.displayOf(custom) === "stack"
    FolderContents {
        id: stackContents
        path: (tile.opensFolder && !tile.isProgramFolder && tile.showsStack && (tile.custom?.folder ?? "") !== "")
            ? tile.dockFolders.expandedPath(tile.custom.folder) : ""
        order: tile.custom?.order ?? "name"
    }
    readonly property var stackEntries: {
        if (!showsStack || custom === null || dockFolders === null) {
            return []
        }
        const list = isProgramFolder ? dockFolders.programEntries(custom) : stackContents.entries
        return list.slice(0, 4)
    }
    readonly property bool hasStackPreview: !folderOpen && showsStack && stackEntries.length > 0
    readonly property var shownStackEntries: hasStackPreview ? stackEntries : []
    required property int margin
    required property var bounce
    // A pressed icon's colours are multiplied by this.
    required property real pressedDarken
    property real smallestAppearScale: 0.1
    // In milliseconds; 0 to appear at once.
    property int appearDuration: 0

    // 0 to 1; the dock fades this tile's shadow and reflection with it.
    property real appeared: 1
    NumberAnimation {
        id: appearAnimation
        target: tile
        property: "appeared"
        from: 0
        to: 1
        duration: tile.appearDuration
        easing.type: Easing.InOutSine
    }
    Component.onCompleted: {
        if (appearDuration > 0) {
            appearAnimation.start()
        }
        if (isLaunching && !running) {
            bounceAnimation.start()
        }
    }

    // Read by the dock's layers that draw this icon's shadow and reflection.
    readonly property string iconSource: {
        if (pictureComing) {
            return ""
        }
        if (hasStackPreview) {
            return themeIcons.forFolderEntry(stackEntries[0])
        }
        if (picture !== "") {
            return picture
        }
        const name = entry !== null ? themeIcons.nameFor(entry) : appId
        if (entry === null && appId === "") {
            return ""
        }
        return themeIcons.fitted(name, foreignIconFill, "application-x-executable")
    }
    readonly property real iconSize: width - 2 * margin
    readonly property real iconX: x + margin

    readonly property var windows: {
        if (entry !== null) {
            return ToplevelManager.toplevels.values.filter(
                window => ApplicationEntry.of(DesktopEntries, window.appId) === tile.entry)
        }
        if (appId !== "") {
            return ToplevelManager.toplevels.values.filter(window => window.appId === tile.appId)
        }
        return []
    }
    readonly property bool running: minimizedWindow === null && windows.length > 0
    // The program's window in front as the pointer came onto the icon; a
    // press on the dock takes the focus from it before the press is handled.
    property var frontWindow: null

    // In pixels; the dock moves the tile up by this and the reflection down.
    property real lift: 0

    // Until the first window appears or bounce.longest_ms has passed.
    property bool launching: false
    property bool externallyLaunching: false
    readonly property bool isLaunching: launching || externallyLaunching
    onIsLaunchingChanged: {
        if (isLaunching && !running) {
            bounceAnimation.start()
        }
    }
    // Set by the dock while a window of this program asks for attention:
    // the icon bounces as for a launch, as a Mac's Dock does, until the
    // program no longer asks or bounce.longest_ms has passed (X11 programs
    // may ask for hours, and an endless bounce never lets the screen rest).
    property bool wantsAttention: false
    readonly property bool bouncesForAttention: wantsAttention && !attentionTired.done
    onWantsAttentionChanged: {
        attentionTired.done = false
        if (wantsAttention) {
            attentionTired.restart()
            bounceAnimation.start()
        }
    }
    Timer {
        id: attentionTired
        property bool done: false
        interval: tile.bounce.longest_ms
        onTriggered: done = true
    }
    onRunningChanged: {
        if (running) {
            launching = false
        }
    }

    Timer {
        interval: tile.bounce.longest_ms
        running: tile.launching
        onTriggered: tile.launching = false
    }

    // One bounce is a parabola, repeated while launching or asking for
    // attention, and always finished.
    SequentialAnimation {
        id: bounceAnimation
        // [factor, offset] of the tile's size.
        readonly property real peak: tile.bounce.height[0] * tile.height + tile.bounce.height[1]

        NumberAnimation {
            target: tile
            property: "lift"
            to: bounceAnimation.peak
            duration: tile.bounce.half_period_ms
            easing.type: Easing.OutQuad
        }
        NumberAnimation {
            target: tile
            property: "lift"
            to: 0
            duration: tile.bounce.half_period_ms
            easing.type: Easing.InQuad
        }
        onFinished: {
            if (tile.isLaunching || tile.bouncesForAttention) {
                bounceAnimation.start()
            }
        }
    }

    readonly property bool showingTileIcon: !tile.hasStackPreview && tile.iconSource !== ""
    readonly property bool useMagnifiedIcon: tile.drawnIconSize > 0 && magnifiedIcon.status === Image.Ready

    Image {
        id: icon
        visible: tile.showingTileIcon && !tile.useMagnifiedIcon
        x: tile.margin
        y: tile.height - height
        width: tile.iconSize
        height: tile.iconSize
        source: tile.iconSource
        scale: tile.smallestAppearScale + (1 - tile.smallestAppearScale) * tile.appeared
        opacity: tile.shownShare

        readonly property real restSide: tile.restingIconSize > 0 ? tile.restingIconSize : width
        sourceSize.width: Math.round(restSide * Screen.devicePixelRatio)
        sourceSize.height: Math.round(restSide * Screen.devicePixelRatio)
        smooth: true

        // Mixing with black by (1 - pressedDarken) multiplies by pressedDarken.
        layer.enabled: press.pressed
        layer.effect: MultiEffect {
            colorization: 1 - tile.pressedDarken
            colorizationColor: "black"
        }
    }

    // Pre-decoded at the largest magnified size with fixed mipmap filtering so
    // entering magnification never stalls or flips mipmap state mid-frame.
    Image {
        id: magnifiedIcon
        visible: tile.showingTileIcon && tile.useMagnifiedIcon
        x: tile.margin
        y: tile.height - height
        width: tile.iconSize
        height: tile.iconSize
        source: (tile.maxIconSize > 0 || tile.drawnIconSize > 0) ? tile.iconSource : ""
        asynchronous: !source.toString().startsWith("image://icon/")
        scale: tile.smallestAppearScale + (1 - tile.smallestAppearScale) * tile.appeared
        opacity: tile.shownShare

        readonly property real maxSide: tile.maxIconSize > 0 ? tile.maxIconSize
            : (tile.drawnIconSize > 0 ? tile.drawnIconSize : width)
        sourceSize.width: Math.round(maxSide * Screen.devicePixelRatio)
        sourceSize.height: Math.round(maxSide * Screen.devicePixelRatio)
        smooth: true
        mipmap: true

        layer.enabled: press.pressed
        layer.effect: MultiEffect {
            colorization: 1 - tile.pressedDarken
            colorizationColor: "black"
        }
    }

    // The number its program asks for; 0 for none.
    property int badgeCount: 0
    property var badgeLooks: ({})
    property string badgeFont: ""
    property string themeDirectory: ""
    DockBadge {
        z: 1
        count: tile.showingTileIcon ? tile.badgeCount : 0
        iconSize: tile.iconSize
        looks: tile.badgeLooks
        themeDirectory: tile.themeDirectory
        fontFamily: tile.badgeFont
        x: icon.x + icon.width - width + tile.iconSize * 0.04
        y: icon.y - tile.iconSize * 0.02
        opacity: icon.opacity
    }

    FolderStackIcon {
        id: stackIcon
        visible: tile.hasStackPreview
        x: tile.margin
        y: tile.height - height
        width: tile.iconSize
        height: tile.iconSize
        entries: tile.stackEntries
        icons: themeIcons
        previewFrame: tile.previewFrame
        drawnWidth: tile.drawnIconSize > 0 ? tile.drawnIconSize : tile.iconSize
        scale: tile.smallestAppearScale + (1 - tile.smallestAppearScale) * tile.appeared
        opacity: tile.shownShare
        pressed: press.pressed
        pressedDarken: tile.pressedDarken
    }

    readonly property string labelText: {
        if (name !== "") {
            return name
        }
        if (minimizedWindow !== null) {
            return minimizedWindow.title
        }
        return ApplicationName.of(entry, choices) ?? appId
    }
    // Set by the dock, which tracks the pointer across all tiles for
    // magnification; a hover handler here would hide it from the dock.
    property bool pointerOver: false
    readonly property bool hovered: pointerOver && press.enabled
    onHoveredChanged: {
        if (hovered) {
            noteFrontWindow()
        }
    }
    function noteFrontWindow() {
        const active = ToplevelManager.activeToplevel
        frontWindow = active !== null && windows.includes(active) ? active : null
    }
    // Another window may come forward (Alt-Tab) while the pointer rests here.
    // A press takes the focus from the window before the click is seen, so a
    // window losing it to none is not noted.
    Connections {
        target: ToplevelManager
        function onActiveToplevelChanged() {
            if (tile.hovered && ToplevelManager.activeToplevel !== null) {
                tile.noteFrontWindow()
            }
        }
    }

    signal menuWanted()
    // A press held this long opens the menu too, as on a Mac (on 10.9, about
    // half a second).
    readonly property int holdForMenuMs: 500
    // A press held until the menu opened may drag on to an item and let go
    // to choose it. These report where, in window coordinates.
    signal menuDragged(real windowX, real windowY)
    signal menuReleased(real windowX, real windowY)
    // The press that opened the menu went on to move the icon instead.
    signal menuGivenUp()

    // While lifted, the dock draws the icon under the pointer instead. Moves
    // are reported through dragMoved; the dock detects the drag's end itself.
    property bool draggable: false
    property bool lifted: false
    // 0 to load the picture at the size it is shown.
    property real drawnIconSize: 0
    signal minimizedWindowWanted(var window)
    signal dragMoved(real windowX, real windowY)
    readonly property real shownShare: lifted ? 0 : appeared

    function activate() {
        if (opensFolder) {
            folderWanted()
            return
        }
        if (shellAction !== "") {
            shellActionWanted(shellAction)
            return
        }
        if (command.length > 0) {
            Quickshell.execDetached(command)
            return
        }
        if (minimizedWindow !== null) {
            // Through the dock: it may be on another desktop.
            minimizedWindowWanted(minimizedWindow)
            return
        }
        if (running) {
            // [dock] click_minimizes: a click on the icon of the program in
            // front minimizes its front window.
            if (frontWindow !== null && !frontWindow.minimized && windows.includes(frontWindow)
                    && (choices?.value("dock", "click_minimizes") ?? false)) {
                frontWindow.minimized = true
                return
            }
            const inView = windows.find(window => !window.minimized)
            if (inView !== undefined) {
                inView.activate()
            } else {
                minimizedWindowWanted(windows[0])
            }
            // In front now, for a second click without leaving the icon.
            frontWindow = inView ?? windows[0]
            return
        }
        if (entry === null) {
            return
        }
        StartProgram.start(Quickshell, entry, null)
        startBouncing()
    }

    // Runs one of the program's own entries (a desktop entry action, such as
    // "New Window"). One that starts the program bounces like a launch.
    function runAction(action) {
        StartProgram.start(Quickshell, entry, action)
        if (!running) {
            startBouncing()
        }
    }

    function startBouncing() {
        launching = true
        bounceAnimation.start()
    }

    MouseArea {
        id: press
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        enabled: tile.entry !== null || tile.appId !== "" || tile.minimizedWindow !== null
                 || tile.command.length > 0
                 || tile.shellAction !== "" || tile.opensFolder

        // In pixels.
        readonly property real dragStartDistance: 8
        property real pressedX: 0
        property real pressedY: 0
        property bool dragging: false
        // The press was held until the menu opened.
        property bool heldForMenu: false

        pressAndHoldInterval: tile.holdForMenuMs
        onPressed: mouse => {
            pressedX = mouse.x
            pressedY = mouse.y
            dragging = false
            heldForMenu = false
        }
        onPressAndHold: mouse => {
            if (dragging || mouse.button !== Qt.LeftButton) {
                // Not taken, so the release still clicks.
                mouse.accepted = false
                return
            }
            heldForMenu = true
            tile.menuWanted()
        }
        onReleased: mouse => {
            if (heldForMenu) {
                const point = mapToItem(null, mouse.x, mouse.y)
                tile.menuReleased(point.x, point.y)
            }
        }
        onPositionChanged: mouse => {
            // Held until the menu opened, then moved along the dock rather
            // than up to the menu: the icon is being moved after all.
            const alongDock = mouse.y >= 0 && Math.abs(mouse.x - pressedX) >= 2 * dragStartDistance
            if (heldForMenu && tile.draggable && alongDock) {
                heldForMenu = false
                tile.menuGivenUp()
            }
            if (heldForMenu) {
                const point = mapToItem(null, mouse.x, mouse.y)
                tile.menuDragged(point.x, point.y)
                return
            }
            if (!tile.draggable || !(pressedButtons & Qt.LeftButton)) {
                return
            }
            if (!dragging && Math.hypot(mouse.x - pressedX, mouse.y - pressedY) < dragStartDistance) {
                return
            }
            dragging = true
            const point = mapToItem(null, mouse.x, mouse.y)
            tile.dragMoved(point.x, point.y)
        }
        onCanceled: dragging = false
        onClicked: mouse => {
            if (dragging) {
                dragging = false
                return
            }
            if (mouse.button === Qt.RightButton) {
                tile.menuWanted()
            } else {
                tile.activate()
            }
        }
    }
}
