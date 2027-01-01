// The window overview: the desktop shrinks onto a stage over a backdrop and
// every window is laid out in view, grouped by program with its icon and
// name. A press on a window activates it; Escape, the key again or a press
// beside the windows closes. `toggle()` is the action "window_overview".
// Theme: [window_overview], [animation.window_overview]; with `drawn_by`
// a theme leaves the overview to the compositor.
//
// The windows are still pictures the compositor takes when the overview
// opens (the shell cannot see other programs' windows); each moves from
// its place on screen to its place in the overview (WindowOverviewLayout.js).
// A strip along the top shows every desktop, to switch to, add or remove;
// the count is [desktops] count among the user's choices.

import QtQuick
import QtQuick.Effects
import Quickshell
import Quickshell.Wayland
import Shell.Native
import "ApplicationEntry.js" as ApplicationEntry
import "ApplicationName.js" as ApplicationName
import "ThemeValues.js" as ThemeValues
import "WindowOverviewLayout.js" as Layout

PanelWindow {
    id: overview

    IconSource {
        id: themeIcons
        choices: overview.userChoices
    }

    required property var settings
    // What the desktop shows behind its windows.
    property var desktopFill: settings.theme.desktop.background
    // For reading and changing the number of desktops.
    required property var userChoices

    readonly property var theme: settings.theme
    readonly property var looks: theme.window_overview ?? ({})
    readonly property var motion: (theme.animation ?? ({})).window_overview ?? ({})
    readonly property var words: settings.config.window_overview ?? ({})
    readonly property string themeDirectory: settings.theme_directory
    readonly property bool showGroupIcons: userChoices.value("window_overview", "show_group_icons") ?? true

    // --- Opening and closing ----------------------------------------------------

    // Open, or on its way there; `shown` follows from 0 to 1 and back.
    // During a 1:1 trackpad swipe, `scrubbing` drives `shown` directly without
    // animation; on release `settleAnim` smoothly finishes to 0 or 1.
    property bool open: false
    property bool scrubbing: false
    property bool catchingUp: false
    property real scrubProgress: 0
    property bool pendingScrub: false
    property bool pendingScrubEnded: false
    property bool pendingCommit: false
    property bool finishingGesture: false
    property real shown: 0
    FrameAnimation {
        id: catchupAnim
        running: overview.catchingUp && overview.scrubbing
        onTriggered: {
            const diff = overview.scrubProgress - overview.shown
            if (Math.abs(diff) < 0.008) {
                overview.shown = overview.scrubProgress
                overview.catchingUp = false
                return
            }
            const dt = Math.min(0.05, Math.max(0.001, frameTime))
            const alpha = 1 - Math.exp(-dt * 26)
            overview.shown += diff * alpha
        }
    }
    FrameAnimation {
        id: settleAnim
        property real from: 0
        property real to: 0
        property real durationMs: 240
        property real elapsedMs: 0
        property string curve: "ease-in-out"
        property bool active: false
        property bool warmupFrame: false
        running: active
        function eased(t) {
            if (curve === "out-cubic") return 1 - Math.pow(1 - t, 3)
            if (curve === "ease-out") return 1 - Math.pow(1 - t, 2)
            if (curve === "ease-in") return t * t
            if (curve === "linear") return t
            return t < 0.5 ? 4 * t * t * t : 1 - Math.pow(-2 * t + 2, 3) / 2
        }
        onTriggered: {
            if (warmupFrame) {
                warmupFrame = false
                return
            }
            const dt = Math.min(20, Math.max(1, frameTime * 1000))
            elapsedMs += dt
            const t = durationMs > 0 ? Math.min(1, elapsedMs / durationMs) : 1
            overview.shown = from + (to - from) * eased(t)
            if (t >= 1) {
                overview.shown = to
                active = false
            }
        }
    }
    function settleTo(targetValue, fromGesture) {
        catchingUp = false
        settleAnim.active = false
        const distance = Math.abs(shown - targetValue)
        if (distance < 0.001) {
            shown = targetValue
            return
        }
        const baseDuration = fromGesture ? 190 : (overview.motion.duration_ms ?? 250)
        if (!fromGesture && shown === 0 && targetValue > 0) {
            shown = 0.001
            settleAnim.warmupFrame = true
        } else {
            if (shown === 0 && targetValue > 0) {
                shown = 0.001
            }
            settleAnim.warmupFrame = false
        }
        settleAnim.from = shown
        settleAnim.to = targetValue
        settleAnim.curve = fromGesture ? "out-cubic" : (overview.motion.curve ?? "ease-in-out")
        settleAnim.durationMs = Math.max(120, Math.round(baseDuration * Math.abs(targetValue - shown)))
        settleAnim.elapsedMs = 0
        settleAnim.active = true
    }
    function finishGesture(commit) {
        finishingGesture = true
        if (commit && !open) {
            open = true
        }
        scrubbing = false
        if (!commit && open) {
            open = false
        }
        finishingGesture = false
        settleTo(commit ? 1 : 0, true)
    }
    onOpenChanged: {
        overviewGesture.setOpen(open)
        if (!open) {
            pendingScrub = false
            pendingScrubEnded = false
            draggedSpace = -1
            draggedSpaceSlot = -1
            removingDesktop = false
        }
        if (!scrubbing && !finishingGesture) {
            settleTo(open ? 1 : 0, false)
        }
    }
    // While true, the dock is kept in front of it.
    readonly property bool showing: open || scrubbing || shown > 0
    onShowingChanged: {
        if (!showing && !pendingScrub && !pendingScrubEnded) {
            allWindows = []
        }
    }

    OverviewGesture {
        id: overviewGesture
        onGestureStarted: {
            settleAnim.active = false
            if (overview.pendingScrub || overview.pendingScrubEnded) {
                overview.pendingScrub = true
                overview.pendingScrubEnded = false
                overview.scrubProgress = 0
                return
            }
            if (!overview.open && overview.allWindows.length === 0) {
                if (pictures.takeOverview === undefined) {
                    return
                }
                overview.pendingScrub = true
                overview.pendingScrubEnded = false
                overview.scrubProgress = 0
                desktops.refresh()
                pictures.takeOverview(overview.pictureSide)
            } else {
                overview.scrubbing = true
                overview.scrubProgress = overview.shown
            }
        }
        onGestureUpdated: progress => {
            overview.scrubProgress = progress
            if (overview.scrubbing && !overview.catchingUp) {
                overview.shown = progress
            }
        }
        onGestureEnded: commit => {
            if (overview.pendingScrub) {
                overview.pendingScrub = false
                overview.pendingScrubEnded = true
                overview.pendingCommit = commit
                return
            }
            if (commit && !overview.open && overview.allWindows.length === 0) {
                if (pictures.takeOverview === undefined) {
                    return
                }
                overview.pendingScrubEnded = true
                overview.pendingCommit = true
                desktops.refresh()
                pictures.takeOverview(overview.pictureSide)
                return
            }
            overview.finishGesture(commit)
        }
    }

    function toggle() {
        pendingScrub = false
        pendingScrubEnded = false
        if (scrubbing) {
            finishGesture(!open)
            return
        }
        if (open) {
            open = false
        } else {
            // Opens once the pictures have arrived (onOverviewTaken).
            if (pictures.takeOverview === undefined) {
                console.warn("window overview: the shell's native module is older than this file;",
                             "rebuild it and start the desktop again")
                return
            }
            // The settings window may have changed the count, unannounced.
            desktops.refresh()
            pictures.takeOverview(pictureSide)
        }
    }

    // All windows as the compositor listed them, most recently used last (on
    // top). Positions are relative to the shown desktop's corner, so a window
    // on the next desktop is a screen's width further right.
    property var allWindows: []

    // The desktop shown, the count and the screen width as they were when the
    // windows were listed, from the same answer so they cannot disagree.
    property int currentDesktop: 0
    property int desktopCount: 1
    property real screenWidth: 0

    function desktopOf(window) {
        return window.desktop ?? currentDesktop
    }

    function windowsOn(desktop) {
        return allWindows.filter(window => desktopOf(window) === desktop)
    }

    readonly property real stageWidth: width > 0 ? width : (screen?.width ?? 0)
    readonly property real stageHeight: height > 0 ? height : (screen?.height ?? 0)
    readonly property var windows: windowsOn(overview.currentDesktop)
    readonly property var placement: Layout.place(windows, windowsArea,
        looks.most_window_scale ?? 0.85, looks.group_gap ?? 50,
        Qt.rect(0, 0, overview.stageWidth, overview.stageHeight))

    // Pictures are taken at this screen's size (the window has no size yet
    // when they are requested), capped so high-DPI screens don't snapshot and
    // copy multi-megapixel textures for small overview tiles.
    readonly property int pictureSide: Math.min(1280, Math.round(
        Math.max(screen?.width ?? 0, screen?.height ?? 0)
        * (looks.most_window_scale ?? 0.85) * (screen?.devicePixelRatio ?? 1)))

    // Falls back to the generic program icon.
    function iconFor(entry) {
        return themeIcons.forEntry(entry, "application-x-executable")
    }

    WindowPictures {
        id: pictures
        screenName: overview.screen?.name ?? ""
        folder: Quickshell.env("XDG_RUNTIME_DIR") + "/mavernix/window-pictures"
    }
    Connections {
        target: pictures
        function onOverviewTaken(taken, shown) {
            if (overview.pendingScrubEnded && !overview.pendingCommit && !overview.open) {
                overview.pendingScrubEnded = false
                overview.pendingScrub = false
                return
            }
            overview.currentDesktop = shown?.current ?? desktops.current
            overview.desktopCount = shown?.count ?? desktops.count
            overview.fullscreenSpaceIndices = desktops.fullscreenSpaces.map(v => Number(v))
            overview.screenWidth = shown?.screenWidth ?? desktops.screenWidth
            overview.allWindows = taken
            overview.hoveredId = -1
            overview.removingDesktop = false
            if (overview.pendingScrub) {
                overview.pendingScrub = false
                overview.scrubbing = true
                if (Math.abs(overview.scrubProgress - overview.shown) > 0.02) {
                    if (overview.shown === 0 && overview.scrubProgress > 0) {
                        overview.shown = 0.001
                    }
                    overview.catchingUp = true
                } else {
                    overview.catchingUp = false
                    overview.shown = overview.scrubProgress
                }
            } else if (overview.pendingScrubEnded) {
                overview.pendingScrubEnded = false
                overview.finishGesture(overview.pendingCommit)
            } else {
                overview.open = true
            }
        }
    }

    // The compositor may switch desktops while the overview is open (swipe or
    // key); follow it, or the old desktop's windows stay on the stage.
    Connections {
        target: desktops
        function onChanged() {
            overview.fullscreenSpaceIndices = desktops.fullscreenSpaces.map(v => Number(v))
            if (overview.open && desktops.current !== overview.currentDesktop) {
                overview.followDesktop(desktops.current)
            }
        }
    }

    // Switches the overview's desktop without asking for the windows again,
    // by shifting the origin all positions are relative to.
    function followDesktop(newDesktop) {
        const desktopsPassed = newDesktop - currentDesktop
        const shift_px = desktopsPassed * screenWidth
        allWindows = allWindows.map(window => Object.assign({}, window, {x: window.x - shift_px}))
        currentDesktop = newDesktop
        hoveredId = -1
    }

    // --- The desktops -----------------------------------------------------------

    Desktops {
        id: desktops
        screenName: overview.screen?.name ?? ""
        // Its windows have been moved away, so the last one is now empty.
        onGapClosed: {
            overview.setDesktopCount(overview.ordinaryDesktops - 1)
            desktops.refresh()
            if (overview.open) {
                pictures.takeOverview(overview.pictureSide)
            }
        }
    }

    // Those holding one full-screen window each come and go with it
    // (the compositor's plugin "fullscreen-desktops").
    property bool dashboardEnabled: false
    readonly property int firstMovableSpace: dashboardEnabled ? 1 : 0
    property var fullscreenSpaceIndices: []
    function isFullscreenSpace(index) {
        return overview.fullscreenSpaceIndices.includes(index)
    }
    readonly property int ordinaryDesktops: {
        let count = 0
        for (let i = firstMovableSpace; i < desktopCount; i++) {
            if (!fullscreenSpaceIndices.includes(i)) {
                count += 1
            }
        }
        return Math.max(1, count)
    }

    function nameOfDesktop(index) {
        if (overview.dashboardEnabled && index === 0) {
            return words.dashboard_name ?? "Dashboard"
        }
        if (overview.isFullscreenSpace(index)) {
            const wins = windowsOn(index)
            const window = wins.find(w => w.fullscreen) ?? wins[0]
            if (window !== undefined) {
                return ApplicationName.of(ApplicationEntry.of(DesktopEntries, window.appId), userChoices)
                    || window.title
            }
            return words.full_screen_name ?? "Full Screen"
        }
        let n = 0
        for (let i = overview.firstMovableSpace; i <= index; i++) {
            if (!overview.isFullscreenSpace(i)) {
                n += 1
            }
        }
        return ordinaryDesktops === 1
            ? (words.desktop_name ?? "Desktop")
            : (words.desktop_numbered_name ?? "Desktop %1").replace("%1", Math.max(1, n))
    }

    readonly property int mostDesktops: userChoices.value("desktops", "most") ?? 16

    // The compositor follows the setting shortly and unannounced, so the
    // pictures are taken again after a delay.
    function setDesktopCount(count) {
        userChoices.set("desktops", "count", count)
        afterCountChange.restart()
    }
    Timer {
        id: afterCountChange
        // Long enough for the session to rewrite the compositor's settings and the
        // compositor to reload them. Also used after moving a window.
        interval: 600
        onTriggered: {
            desktops.refresh()
            if (overview.open) {
                pictures.takeOverview(overview.pictureSide)
            }
        }
    }

    function addDesktop() {
        if (overview.ordinaryDesktops < mostDesktops) {
            setDesktopCount(overview.ordinaryDesktops + 1)
        }
    }

    property bool removingDesktop: false
    function removeDesktop(index) {
        if (overview.removingDesktop) {
            return
        }
        if (!overview.isFullscreenSpace(index) && index >= overview.firstMovableSpace && overview.ordinaryDesktops > 1) {
            overview.removingDesktop = true
            desktops.closeGap(index, overview.firstMovableSpace)
        }
    }

    function moveSpace(from, to) {
        if (from === to || from < overview.firstMovableSpace || to < overview.firstMovableSpace ||
            from >= overview.desktopCount || to >= overview.desktopCount) {
            return
        }
        function mapIndex(i) {
            if (i === from) return to
            if (from < to && i > from && i <= to) return i - 1
            if (from > to && i >= to && i < from) return i + 1
            return i
        }
        const oldCurrent = overview.currentDesktop
        const newCurrent = mapIndex(oldCurrent)
        overview.allWindows = overview.allWindows.map(w => {
            const oldD = overview.desktopOf(w)
            const newD = mapIndex(oldD)
            const shift = ((newD - newCurrent) - (oldD - oldCurrent)) * overview.screenWidth
            return Object.assign({}, w, { desktop: newD, x: w.x + shift })
        })
        overview.fullscreenSpaceIndices = overview.fullscreenSpaceIndices.map(i => mapIndex(i))
        overview.currentDesktop = newCurrent
        desktops.moveSpace(from, to)
        afterCountChange.restart()
    }

    function goToDesktop(index) {
        desktops.show(index)
        open = false
    }

    // --- Taking a window to another desktop -------------------------------------
    //
    // Dragging a window's picture onto a desktop in the strip moves it there.

    // -1 for none.
    property int draggedId: -1
    property point dragOffset: Qt.point(0, 0)
    property point dragCursor: Qt.point(0, 0)
    property point dragAnchor: Qt.point(0, 0)
    property real dragStartY: 0
    property int dragTarget: -1
    property bool dragInStrip: false
    readonly property string dragShrinkMode: userChoices.value("desktops", "window_overview_drag")
        ?? (settings.config?.desktops?.window_overview_drag ?? "off")
    property int draggedSpace: -1
    property real draggedSpaceX: 0
    property int draggedSpaceSlot: -1

    function stripPictureX(index) {
        return (stageWidth - stripPictureWidth) / 2 + (index - (overview.desktopCount - 1) / 2) * stripPitch
    }

    // -1 for none.
    function desktopPictureAt(x, y) {
        const top = stripLooks.top ?? 22
        if (looks.strip === undefined || y < top || y > top + stripPictureHeight) {
            return -1
        }
        for (let index = overview.firstMovableSpace; index < overview.desktopCount; index++) {
            if (overview.isFullscreenSpace(index)) {
                continue
            }
            const left = stripPictureX(index)
            if (x >= left && x <= left + stripPictureWidth) {
                return index
            }
        }
        return -1
    }

    // Keeps the window's position relative to its desktop.
    function sendToDesktop(window, desktop) {
        const desktopsAway = desktop - desktopOf(window)
        if (desktopsAway === 0) {
            return
        }
        desktops.placeWindow(window.id, window.x + desktopsAway * overview.screenWidth, window.y,
                             window.width, window.height)
        afterCountChange.restart()
    }

    function choose(id) {
        pictures.focusWindow(id)
        open = false
    }

    // --- The window -------------------------------------------------------------

    visible: showing && keepShown.canShow
    KeepShown {
        id: keepShown
        target: overview
    }
    anchors {
        left: true
        right: true
        top: true
        bottom: true
    }
    exclusionMode: ExclusionMode.Ignore
    // Above windows but below what the shell raises (the dock); the panel
    // shares this layer and is concealed meanwhile.
    property var fullScreen: null
    WlrLayershell.layer: fullScreen?.active ? WlrLayer.Overlay : WlrLayer.Top
    // By this name the compositor puts it below the dock there.
    WlrLayershell.namespace: "mavernix-window-overview"
    WlrLayershell.keyboardFocus: showing ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None
    color: "transparent"

    Item {
        anchors.fill: parent
        focus: true
        Keys.onEscapePressed: overview.open = false
    }

    // --- Backdrop and stage -----------------------------------------------------

    // The shrunk desktop, placed by shares of the screen size.
    readonly property real stageScale: looks.stage_scale ?? 0.7
    readonly property rect stage: Qt.rect(
        (stageWidth - stageWidth * stageScale) / 2,
        stageHeight * (looks.stage_top_share ?? ((1 - stageScale) / 2)),
        stageWidth * stageScale, stageHeight * stageScale)

    // Where the windows may lie: between the desktop strip and the dock.
    readonly property rect windowsArea: {
        const side = looks.windows_side_margin ?? 30
        const top = stageHeight * (looks.windows_top_share ?? 0.2)
        const bottom = stageHeight * (looks.windows_bottom_share ?? 0.78)
        return Qt.rect(side, top, stageWidth - 2 * side, bottom - top)
    }

    // Interpolates between the on-screen value and the overview value.
    function between(onScreen, inOverview) {
        return onScreen + (inOverview - onScreen) * shown
    }

    MouseArea {
        anchors.fill: parent
        onClicked: overview.open = false
    }

    Fill {
        anchors.fill: parent
        fill: overview.looks.backdrop ?? ({ color: "#303034" })
        themeDirectory: overview.themeDirectory
        // Opaque from the start, hiding the real windows; the full-screen stage
        // covers it at first.
    }

    Item {
        id: stageItem
        x: overview.between(0, overview.stage.x)
        y: overview.between(0, overview.stage.y)
        width: overview.stageWidth
        height: overview.stageHeight
        transformOrigin: Item.TopLeft
        scale: overview.stageWidth > 0 ? overview.between(1, overview.stageScale) : 1

        RectangularShadow {
            visible: overview.stageScale < 1 && overview.looks.stage_shadow !== undefined
            anchors.fill: parent
            color: ThemeValues.color(overview.looks.stage_shadow?.color ?? "#00000000")
            blur: (overview.looks.stage_shadow?.blur ?? 0) / overview.stageScale
            opacity: overview.shown
        }
        Fill {
            id: desktopFill
            anchors.fill: parent
            fill: overview.desktopFill
            themeDirectory: overview.themeDirectory
        }
        ShaderEffectSource {
            id: blurredStageSource
            visible: false
            sourceItem: desktopFill
            textureSize: Qt.size(Math.max(1, Math.round(overview.stageWidth / 2)),
                                 Math.max(1, Math.round(overview.stageHeight / 2)))
            smooth: true
            live: false
            function refresh() {
                if ((overview.looks.stage_blur ?? 0) > 0 && overview.stageWidth > 0 && overview.stageHeight > 0) {
                    scheduleUpdate()
                }
            }
            Component.onCompleted: refresh()
            Connections {
                target: desktopFill
                function onFillChanged() { blurredStageSource.refresh() }
                function onReadyChanged() { if (desktopFill.ready) blurredStageSource.refresh() }
                function onWidthChanged() { blurredStageSource.refresh() }
                function onHeightChanged() { blurredStageSource.refresh() }
            }
        }
        MultiEffect {
            readonly property real baseOffset: overview.theme.blur?.offset ?? 1.7
            readonly property real chosenOffset: overview.userChoices.value("blur", "offset") ?? baseOffset
            readonly property real blurScale: baseOffset > 0 ? chosenOffset / baseOffset : 1.0
            visible: (overview.looks.stage_blur ?? 0) > 0
            anchors.fill: parent
            source: blurredStageSource
            blurEnabled: visible
            blurMax: 64
            blur: Math.min(1, (3 * (overview.looks.stage_blur ?? 0) * blurScale) / 64)
            layer.enabled: visible
            layer.textureSize: Qt.size(Math.max(1, Math.round(overview.stageWidth / 2)),
                                       Math.max(1, Math.round(overview.stageHeight / 2)))
            opacity: overview.shown
        }
        Rectangle {
            visible: overview.looks.stage_veil !== undefined && overview.looks.stage_veil_edge === undefined
            anchors.fill: parent
            color: ThemeValues.color(overview.looks.stage_veil ?? "#00000000")
            opacity: overview.shown
        }
        // The same, from the middle to stage_veil_edge at the stage's sides.
        Canvas {
            visible: overview.looks.stage_veil !== undefined && overview.looks.stage_veil_edge !== undefined
            anchors.fill: parent
            opacity: overview.shown
            readonly property var colors: [overview.looks.stage_veil, overview.looks.stage_veil_edge]
            onColorsChanged: requestPaint()
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()
            onVisibleChanged: if (visible) requestPaint()
            onPaint: {
                const context = getContext("2d")
                context.reset()
                const veil = context.createRadialGradient(width / 2, height / 2, 0, width / 2, height / 2, width / 2)
                colors.forEach((color, at) => veil.addColorStop(at, ThemeValues.color(color ?? "#00000000")))
                context.fillStyle = veil
                context.fillRect(0, 0, width, height)
            }
        }
    }

    // --- The strip of desktops --------------------------------------------------

    readonly property var stripLooks: looks.strip ?? ({})
    readonly property real stripBaseScale: stripLooks.picture_scale ?? 0.1
    readonly property real stripBaseGap: stripLooks.picture_gap ?? 40
    readonly property real stripSidePadding: Math.max(48, Math.min(80, stageWidth * 0.045))
    readonly property real stripAvailableWidth: Math.max(1, stageWidth - 2 * stripSidePadding)
    readonly property real stripMinGap: Math.min(stripBaseGap, 20)
    readonly property real stripPictureGap: {
        const n = Math.max(1, desktopCount)
        if (n <= 1 || stageWidth <= 0) {
            return stripBaseGap
        }
        const baseW = stageWidth * stripBaseScale
        if (n * baseW + (n - 1) * stripBaseGap <= stripAvailableWidth) {
            return stripBaseGap
        }
        if (n * baseW + (n - 1) * stripMinGap <= stripAvailableWidth) {
            return (stripAvailableWidth - n * baseW) / (n - 1)
        }
        return Math.min(stripMinGap, (stripAvailableWidth * 0.18) / (n - 1))
    }
    readonly property real stripScale: {
        const n = Math.max(1, desktopCount)
        if (n <= 1 || stageWidth <= 0) {
            return stripBaseScale
        }
        const needed = n * stageWidth * stripBaseScale + (n - 1) * stripPictureGap
        if (needed <= stripAvailableWidth) {
            return stripBaseScale
        }
        return Math.max(0.02, (stripAvailableWidth - (n - 1) * stripPictureGap) / (n * stageWidth))
    }
    readonly property real stripPictureWidth: stageWidth * stripScale
    readonly property real stripPictureHeight: stageHeight * stripScale
    readonly property real stripPitch: stripPictureWidth + stripPictureGap
    readonly property bool stripCollapses: stripLooks.collapse_on_idle ?? false
    readonly property real stripCollapsedHeight: stripLooks.collapsed_height ?? 34
    readonly property real stripExpandedHeight: (stripLooks.top ?? 22) + stripPictureHeight + (stripLooks.bottom_padding ?? 38)
    readonly property bool stripWanted: !stripCollapses || (open && (stripHover.hovered || dragInStrip || draggedSpace !== -1))
    property real stripExpand: stripWanted ? 1 : 0
    Behavior on stripExpand {
        enabled: overview.stripCollapses
        NumberAnimation {
            duration: 200
            easing.type: Easing.OutCubic
        }
    }
    readonly property real stripBackdropHeight: stripCollapses
        ? (stripCollapsedHeight + stripExpand * (stripExpandedHeight - stripCollapsedHeight))
        : stripExpandedHeight

    // `live: false`: wallpaper only needs re-capturing on change, never per open
    // or animation frame; render straight at thumbnail size to avoid 8 full-res FBOs.
    component SmallDesktop: ShaderEffectSource {
        id: smallDesktopSource
        sourceItem: desktopFill
        textureSize: Qt.size(
            Math.max(1, Math.round(overview.stripPictureWidth * (overview.screen?.devicePixelRatio ?? 1))),
            Math.max(1, Math.round(overview.stripPictureHeight * (overview.screen?.devicePixelRatio ?? 1))))
        mipmap: false
        smooth: true
        live: false
        property bool sizedOnce: false
        function refresh() {
            if (overview.stripPictureWidth > 0 && overview.stripPictureHeight > 0) {
                sizedOnce = true
                smallDesktopSource.scheduleUpdate()
            }
        }
        Component.onCompleted: refresh()
        Connections {
            target: desktopFill
            function onFillChanged() { smallDesktopSource.refresh() }
            function onReadyChanged() { if (desktopFill.ready) smallDesktopSource.refresh() }
            function onWidthChanged() { smallDesktopSource.refresh() }
            function onHeightChanged() { smallDesktopSource.refresh() }
        }
        Connections {
            target: overview
            function onStripPictureWidthChanged() {
                if (overview.stripPictureWidth > 0 && (!smallDesktopSource.sizedOnce || overview.open)) {
                    smallDesktopSource.refresh()
                }
            }
        }
    }

    Item {
        id: strip
        visible: overview.looks.strip !== undefined
        opacity: overview.shown
        width: parent.width
        height: overview.stripBackdropHeight
        y: (overview.shown - 1) * (overview.stripLooks.slide ?? 30)
        clip: overview.stripCollapses

        HoverHandler {
            id: stripHover
        }

        Fill {
            visible: overview.stripLooks.background !== undefined
            width: parent.width
            height: overview.stripBackdropHeight
            fill: overview.stripLooks.background ?? ({ color: "#00000000" })
            themeDirectory: overview.themeDirectory
        }
        Rectangle {
            visible: overview.stripLooks.separator !== undefined
            y: overview.stripBackdropHeight - 1
            width: parent.width
            height: 1
            color: ThemeValues.color(overview.stripLooks.separator ?? "#00000000")
        }

        // Compact collapsed Spaces bar shown on Mojave/post-Yosemite until hovered.
        Item {
            visible: overview.stripCollapses && overview.stripExpand < 1
            opacity: Math.max(0, 1 - overview.stripExpand * 1.4)
            width: parent.width
            height: overview.stripCollapsedHeight

            Row {
                anchors.centerIn: parent
                spacing: Math.min(20, Math.max(4, Math.floor((parent.width - 120) / Math.max(1, overview.desktopCount) - 80)))

                Repeater {
                    model: overview.desktopCount

                    Item {
                        required property int index
                        readonly property bool current: index === overview.currentDesktop
                        width: collapsedLabel.width + 18
                        height: overview.stripCollapsedHeight - 8

                        Rectangle {
                            anchors.fill: parent
                            radius: 5
                            color: current
                                ? ThemeValues.color("#ffffff2e")
                                : (collapsedMouse.containsMouse ? ThemeValues.color("#ffffff18") : "transparent")
                        }
                        OverviewLabel {
                            id: collapsedLabel
                            anchors.centerIn: parent
                            maxWidth: Math.max(40, Math.floor((strip.width - 110) / Math.max(1, overview.desktopCount)) - 22)
                            text: overview.nameOfDesktop(index)
                        }
                        MouseArea {
                            id: collapsedMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: overview.goToDesktop(parent.index)
                        }
                    }
                }
            }

            MouseArea {
                visible: overview.ordinaryDesktops < overview.mostDesktops
                anchors.right: parent.right
                anchors.rightMargin: 14
                anchors.verticalCenter: parent.verticalCenter
                width: 24
                height: 24
                onClicked: overview.addDesktop()

                Text {
                    anchors.centerIn: parent
                    text: "+"
                    color: ThemeValues.color("#ffffffcc")
                    font.pixelSize: 18
                    font.bold: true
                }
            }
        }

        Repeater {
            model: overview.desktopCount

            Item {
                id: desktopItem
                required property int index

                readonly property int displaySlot: {
                    if (overview.draggedSpace === -1 || desktopItem.index < overview.firstMovableSpace) {
                        return desktopItem.index
                    }
                    if (desktopItem.index === overview.draggedSpace) {
                        return overview.draggedSpaceSlot
                    }
                    if (overview.draggedSpace < overview.draggedSpaceSlot &&
                        desktopItem.index > overview.draggedSpace && desktopItem.index <= overview.draggedSpaceSlot) {
                        return desktopItem.index - 1
                    }
                    if (overview.draggedSpace > overview.draggedSpaceSlot &&
                        desktopItem.index >= overview.draggedSpaceSlot && desktopItem.index < overview.draggedSpace) {
                        return desktopItem.index + 1
                    }
                    return desktopItem.index
                }

                visible: !overview.stripCollapses || overview.stripExpand > 0
                opacity: overview.stripCollapses ? overview.stripExpand : 1
                z: overview.draggedSpace === desktopItem.index ? 10 : 0
                width: overview.stripPictureWidth
                height: overview.stripPictureHeight
                x: overview.draggedSpace === desktopItem.index
                    ? overview.draggedSpaceX
                    : overview.stripPictureX(desktopItem.displaySlot)
                y: overview.stripLooks.top ?? 22
                Behavior on x {
                    enabled: overview.draggedSpace !== -1 && overview.draggedSpace !== desktopItem.index
                    NumberAnimation {
                        duration: 180
                        easing.type: Easing.OutCubic
                    }
                }

                SmallDesktop {
                    anchors.fill: parent
                }
                Item {
                    anchors.fill: parent
                    clip: true

                    Repeater {
                        model: overview.windowsOn(desktopItem.index)

                        Image {
                            required property var modelData
                            readonly property real scaleDown: overview.stripScale
                            // Positions are relative to the shown desktop; here, to its own.
                            x: (modelData.x - (desktopItem.index - overview.currentDesktop) * overview.screenWidth) * scaleDown
                            y: modelData.y * scaleDown
                            width: modelData.width * scaleDown
                            height: modelData.height * scaleDown
                            source: modelData.picture
                            cache: true
                            smooth: true
                            mipmap: true
                        }
                    }
                }
                Rectangle {
                    readonly property real lineWidth: overview.stripLooks.mark_width ?? 2
                    visible: desktopItem.index === overview.currentDesktop || desktopItem.index === overview.dragTarget
                    anchors.fill: parent
                    anchors.margins: -lineWidth
                    color: "transparent"
                    border.width: lineWidth
                    border.color: ThemeValues.color(overview.stripLooks.mark_color ?? "#ffffff")
                }
                OverviewLabel {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: parent.height + (overview.stripLooks.name_gap ?? 12)
                    maxWidth: Math.max(desktopItem.width, desktopItem.width + overview.stripPictureGap - 8)
                    text: overview.nameOfDesktop(desktopItem.index)
                }

                MouseArea {
                    id: desktopArea
                    anchors.fill: parent
                    hoverEnabled: true
                    property real pressedStripX: 0
                    property real itemStartX: 0
                    property bool wasDragged: false

                    readonly property bool canReorder:
                        desktopItem.index >= overview.firstMovableSpace
                        && (overview.desktopCount - overview.firstMovableSpace) > 1

                    onPressed: mouse => {
                        pressedStripX = mapToItem(strip, mouse.x, mouse.y).x
                        itemStartX = desktopItem.x
                        wasDragged = false
                    }
                    onPositionChanged: mouse => {
                        if (!pressed || !canReorder) {
                            return
                        }
                        const nowStripX = mapToItem(strip, mouse.x, mouse.y).x
                        const dx = nowStripX - pressedStripX
                        if (!wasDragged && Math.abs(dx) < 8) {
                            return
                        }
                        wasDragged = true
                        const minX = overview.stripPictureX(overview.firstMovableSpace)
                        const maxX = overview.stripPictureX(overview.desktopCount - 1)
                        const newX = Math.max(minX, Math.min(maxX, itemStartX + dx))
                        overview.draggedSpace = desktopItem.index
                        overview.draggedSpaceX = newX
                        const rawSlot = Math.round((newX - overview.stripPictureX(0)) / overview.stripPitch)
                        overview.draggedSpaceSlot = Math.max(overview.firstMovableSpace,
                            Math.min(overview.desktopCount - 1, rawSlot))
                    }
                    onReleased: {
                        if (wasDragged) {
                            const to = overview.draggedSpaceSlot
                            overview.draggedSpace = -1
                            overview.draggedSpaceSlot = -1
                            if (to >= overview.firstMovableSpace && to !== desktopItem.index) {
                                overview.moveSpace(desktopItem.index, to)
                            }
                        } else {
                            overview.goToDesktop(desktopItem.index)
                        }
                        wasDragged = false
                    }
                    onCanceled: {
                        overview.draggedSpace = -1
                        overview.draggedSpaceSlot = -1
                        wasDragged = false
                    }
                }

                // The remove button, on the picture's corner after the pointer rests a
                // while. The only desktop cannot be removed.
                readonly property var closeButton: overview.stripLooks.close_button ?? ({})
                readonly property real closeSize: desktopItem.closeButton.size ?? 24
                readonly property bool removable:
                    !overview.isFullscreenSpace(desktopItem.index)
                    && desktopItem.index >= overview.firstMovableSpace
                    && overview.ordinaryDesktops > 1
                property bool rested: false
                readonly property bool closeShown: desktopItem.removable && desktopItem.rested && overview.draggedSpace === -1
                HoverHandler {
                    id: pointerOver
                    // The button overhangs the corner; the pointer there is still "on".
                    margin: desktopItem.closeSize / 2 + 4
                }
                readonly property bool desktopHovered: pointerOver.hovered || desktopArea.containsMouse
                    || closeCircle.hovered || closeArea.containsMouse
                onDesktopHoveredChanged: {
                    if (desktopHovered) {
                        restingOnPicture.restart()
                    } else {
                        restingOnPicture.stop()
                        desktopItem.rested = false
                    }
                }
                Timer {
                    id: restingOnPicture
                    interval: Math.min(overview.stripLooks.close_delay_ms ?? 150, 150)
                    onTriggered: desktopItem.rested = true
                }
                // Without the theme's picture, a plain round button.
                CloseCircle {
                    id: closeCircle
                    z: 5
                    opacity: (overview.stripLooks.close_button === undefined && desktopItem.closeShown) ? 1 : 0
                    visible: opacity > 0
                    Behavior on opacity { NumberAnimation { duration: 120 } }
                    x: -width / 2
                    y: -height / 2
                    onClicked: overview.removeDesktop(desktopItem.index)
                }
                Image {
                    id: closeImage
                    z: 5
                    opacity: (overview.stripLooks.close_button !== undefined && desktopItem.closeShown) ? 1 : 0
                    visible: opacity > 0
                    Behavior on opacity { NumberAnimation { duration: 120 } }
                    source: overview.stripLooks.close_button !== undefined
                        ? "file://" + overview.themeDirectory + "/"
                            + (closeArea.pressed ? (desktopItem.closeButton.pressed ?? desktopItem.closeButton.image)
                                                 : desktopItem.closeButton.image)
                        : ""
                    width: desktopItem.closeButton.size ?? 0
                    height: desktopItem.closeButton.size ?? 0
                    x: -width / 2
                    y: -height / 2

                    MouseArea {
                        id: closeArea
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: overview.removeDesktop(desktopItem.index)
                    }
                }
            }
        }

        // The add tile: a desktop picture with a plus that slides halfway out of
        // the far top corner when the pointer comes near.
        Item {
            id: addTile
            readonly property var tile: overview.stripLooks.add_tile ?? ({})
            readonly property bool wanted: nearCorner.containsMouse && overview.ordinaryDesktops < overview.mostDesktops
            // 0 hidden, 1 fully out.
            property real out: wanted ? 1 : 0
            Behavior on out {
                NumberAnimation {
                    duration: addTile.tile.slide_ms ?? 150
                }
            }

            visible: (!overview.stripCollapses || overview.stripExpand > 0) && out > 0
            opacity: overview.stripCollapses ? overview.stripExpand : 1
            width: overview.stripPictureWidth
            height: overview.stripPictureHeight
            x: strip.width - out * width * (tile.shown_share ?? 0.5)
            y: overview.stripLooks.top ?? 22

            SmallDesktop {
                anchors.fill: parent
                opacity: addTile.tile.opacity ?? 0.6
            }
            // Without the theme's picture, a plain plus.
            Text {
                visible: addTile.tile.image === undefined
                text: "+"
                color: "white"
                font.pixelSize: 28
                font.bold: true
                style: Text.Raised
                styleColor: "#80000000"
                x: (parent.width * (addTile.tile.shown_share ?? 0.5) - width) / 2
                anchors.verticalCenter: parent.verticalCenter
            }
            Image {
                source: addTile.tile.image !== undefined ? "file://" + overview.themeDirectory + "/" + addTile.tile.image : ""
                width: (addTile.tile.image_size ?? [24, 24])[0]
                height: (addTile.tile.image_size ?? [24, 24])[1]
                x: (parent.width * (addTile.tile.shown_share ?? 0.5) - width) / 2
                anchors.verticalCenter: parent.verticalCenter
            }
        }
        MouseArea {
            id: nearCorner
            width: overview.stripPictureWidth
            height: strip.height + (overview.stripLooks.name_gap ?? 12)
            x: strip.width - width
            hoverEnabled: true
            onClicked: overview.addDesktop()
        }
    }

    // Bold light text, with an optional dark shadow one row lower.
    component OverviewLabel: Item {
        id: label
        property string text: ""
        property real maxWidth: 0
        readonly property var face: overview.theme.fonts.window_overview_label ?? overview.theme.fonts.interface
        width: maxWidth > 0 ? Math.min(front.implicitWidth, maxWidth) : front.implicitWidth
        height: front.implicitHeight

        Text {
            visible: overview.looks.label_shadow_color !== undefined
            y: 1
            width: label.width
            elide: label.maxWidth > 0 ? Text.ElideRight : Text.ElideNone
            horizontalAlignment: Text.AlignHCenter
            text: label.text
            color: ThemeValues.color(overview.looks.label_shadow_color ?? "#00000000")
            font: front.font
        }
        Text {
            id: front
            width: label.width
            elide: label.maxWidth > 0 ? Text.ElideRight : Text.ElideNone
            horizontalAlignment: Text.AlignHCenter
            text: label.text
            color: ThemeValues.color(overview.looks.label_color ?? "#ffffff")
            font.family: label.face.family
            font.pixelSize: label.face.size
            font.bold: label.face.bold ?? true
        }
    }

    // --- The windows ------------------------------------------------------------

    // -1 for none.
    property int hoveredId: -1

    Repeater {
        model: overview.windows

        Item {
            id: windowItem
            required property var modelData
            readonly property var place: overview.placement.places[modelData.id]
                ?? ({ x: modelData.x, y: modelData.y, width: modelData.width, height: modelData.height })

            readonly property bool dragged: overview.draggedId === windowItem.modelData.id
            readonly property bool hovered: overview.hoveredId === windowItem.modelData.id
            readonly property string windowTitle: modelData.title
                || (ApplicationName.of(ApplicationEntry.of(DesktopEntries, modelData.appId), overview.userChoices)
                    ?? modelData.appId)
            readonly property real startScale: place.width > 0 ? modelData.width / place.width : 1
            readonly property real thumbScale: overview.stageWidth > 0 && place.width > 0
                ? Math.min(1, Math.max(0.08, overview.stripScale * startScale))
                : 1
            readonly property real dragProgress: {
                if (!dragged) {
                    return 0
                }
                const targetY = (overview.stripLooks.top ?? 22) + overview.stripPictureHeight / 2
                const startY = Math.max(targetY + 1, overview.dragStartY)
                return Math.max(0, Math.min(1, (startY - overview.dragCursor.y) / (startY - targetY)))
            }
            readonly property real grabScale: 1
            readonly property real targetScale: dragged
                ? (overview.dragShrinkMode === "toward_strip"
                    ? (grabScale + (thumbScale - grabScale) * dragProgress)
                    : (overview.dragShrinkMode === "immediate" ? thumbScale : 1))
                : overview.between(startScale, 1)
            property real shownDragScale: 1
            NumberAnimation {
                id: dragScaleAnim
                target: windowItem
                property: "shownDragScale"
                easing.type: Easing.OutCubic
            }
            onDraggedChanged: {
                dragScaleAnim.stop()
                if (dragged) {
                    shownDragScale = 1
                    if (overview.dragShrinkMode !== "off") {
                        dragScaleAnim.from = 1
                        dragScaleAnim.to = overview.dragShrinkMode === "toward_strip" ? grabScale : thumbScale
                        dragScaleAnim.duration = overview.dragShrinkMode === "toward_strip" ? 75 : 220
                        dragScaleAnim.start()
                    }
                }
            }
            onTargetScaleChanged: {
                if (dragged && overview.dragShrinkMode === "toward_strip") {
                    dragScaleAnim.stop()
                    dragScaleAnim.from = shownDragScale
                    dragScaleAnim.to = grabScale + (thumbScale - grabScale) * dragProgress
                    dragScaleAnim.duration = 75
                    dragScaleAnim.start()
                }
            }
            x: dragged && overview.dragShrinkMode !== "off"
                ? overview.dragCursor.x - overview.dragAnchor.x * shownDragScale
                : overview.between(modelData.x, place.x) + (dragged ? overview.dragOffset.x : 0)
            y: dragged && overview.dragShrinkMode !== "off"
                ? overview.dragCursor.y - overview.dragAnchor.y * shownDragScale
                : overview.between(modelData.y, place.y) + (dragged ? overview.dragOffset.y : 0)
            width: place.width
            height: place.height
            transformOrigin: Item.TopLeft
            scale: dragged ? shownDragScale : targetScale
            z: dragged ? 10 : (hovered ? 1 : 0)

            Fill {
                readonly property real reach: overview.looks.selection_reach ?? 4
                visible: overview.hoveredId === windowItem.modelData.id && overview.open
                    && overview.looks.selection !== undefined
                anchors.fill: parent
                anchors.margins: -reach
                fill: overview.looks.selection ?? ({ color: "#00000000" })
                themeDirectory: overview.themeDirectory
            }
            Image {
                anchors.fill: parent
                source: windowItem.modelData.picture
                cache: true
                smooth: true
                mipmap: true
            }
            MouseArea {
                anchors.fill: parent
                hoverEnabled: true
                onEntered: overview.hoveredId = windowItem.modelData.id
                onExited: {
                    if (overview.hoveredId === windowItem.modelData.id) {
                        overview.hoveredId = -1
                    }
                }
                // Movement beyond this makes a press a drag.
                readonly property real dragStart: 8
                // In screen coordinates, since the item itself moves with the drag.
                property point pressedAt: Qt.point(0, 0)
                property bool wasDragged: false

                onPressed: mouse => {
                    pressedAt = mapToItem(null, mouse.x, mouse.y)
                    wasDragged = false
                }
                onPositionChanged: mouse => {
                    if (!pressed) {
                        return
                    }
                    const now = mapToItem(null, mouse.x, mouse.y)
                    const moved = Qt.point(now.x - pressedAt.x, now.y - pressedAt.y)
                    if (!wasDragged && Math.hypot(moved.x, moved.y) < dragStart) {
                        return
                    }
                    if (!wasDragged) {
                        overview.dragAnchor = Qt.point(mouse.x, mouse.y)
                        overview.dragStartY = pressedAt.y
                    }
                    wasDragged = true
                    overview.draggedId = windowItem.modelData.id
                    overview.dragOffset = moved
                    overview.dragCursor = now
                    overview.dragInStrip = now.y <= overview.stripExpandedHeight
                    overview.dragTarget = overview.desktopPictureAt(now.x, now.y)
                }
                onReleased: {
                    if (wasDragged && overview.dragTarget !== -1) {
                        overview.sendToDesktop(windowItem.modelData, overview.dragTarget)
                    }
                    overview.draggedId = -1
                    overview.dragOffset = Qt.point(0, 0)
                    overview.dragInStrip = false
                    overview.dragTarget = -1
                }
                onClicked: {
                    if (!wasDragged) {
                        overview.choose(windowItem.modelData.id)
                    }
                }
            }
            // Under the pointer, a button on the corner closes the window
            // without going to it first.
            CloseCircle {
                visible: (overview.looks.close_button ?? true)
                    && overview.hoveredId === windowItem.modelData.id && overview.open && !windowItem.dragged
                // Inside the picture, so that the pointer on it is still on the window.
                x: 6
                y: 6
                onClicked: {
                    desktops.closeWindow(windowItem.modelData.id)
                    overview.hoveredId = -1
                }
            }
            Item {
                readonly property var labelLooks: overview.looks.hover_label ?? ({})
                readonly property real sidePadding: labelLooks.padding ?? 10
                visible: !overview.showGroupIcons && windowItem.hovered && overview.open
                    && !windowItem.dragged && overview.shown === 1 && windowItem.windowTitle !== ""
                enabled: false
                anchors.centerIn: parent
                width: Math.min(Math.max(40, parent.width - 20), hoverTitle.implicitWidth + 2 * sidePadding)
                height: labelLooks.height ?? (hoverTitle.implicitHeight + 8)

                Fill {
                    anchors.fill: parent
                    fill: parent.labelLooks.background ?? ({
                        color: "#dcdce0d6",
                        radius: 5,
                        border: { color: "#00000026", width: 1 }
                    })
                    themeDirectory: overview.themeDirectory
                }
                Text {
                    id: hoverTitle
                    readonly property var face: overview.theme.fonts.window_overview_label ?? overview.theme.fonts.interface
                    anchors.centerIn: parent
                    width: Math.min(implicitWidth, parent.width - 2 * parent.sidePadding)
                    elide: Text.ElideMiddle
                    text: windowItem.windowTitle
                    color: ThemeValues.color(parent.labelLooks.text_color ?? "#1d1d1f")
                    font.family: face.family
                    font.pixelSize: face.size
                    font.bold: face.bold ?? false
                }
            }
        }
    }

    // A round close button drawn without the theme: dark, with a light cross.
    component CloseCircle: Rectangle {
        id: circle
        signal clicked()
        readonly property bool hovered: circleArea.containsMouse
        width: 24
        height: 24
        radius: width / 2
        color: circleArea.pressed ? "#303030" : (circleArea.containsMouse ? "#666666" : "#4a4a4a")
        border.color: "#ffffffcc"
        border.width: 2
        Text {
            anchors.centerIn: parent
            anchors.verticalCenterOffset: -1
            text: "×"
            color: "white"
            font.pixelSize: 18
            font.bold: true
        }
        // No hover of its own, so the window under it keeps the pointer's hover.
        MouseArea {
            id: circleArea
            anchors.fill: parent
            hoverEnabled: true
            onClicked: circle.clicked()
        }
    }

    // --- Each program's icon and name, under its windows ------------------------

    Repeater {
        model: overview.placement.groups

        Item {
            id: groupItem
            required property var modelData
            readonly property var entry: ApplicationEntry.of(DesktopEntries, modelData.appId)
            readonly property real iconSize: overview.looks.group_icon_size ?? 32

            visible: overview.showGroupIcons
            opacity: overview.shown
            x: modelData.x
            y: modelData.y
            width: modelData.width
            height: modelData.height

            // An optional soft shadow picture, at its own size, centred a little below
            // the icon.
            Image {
                readonly property var shadow: overview.looks.group_icon_shadow ?? ({})
                visible: overview.looks.group_icon_shadow?.image !== undefined
                source: visible ? "file://" + overview.themeDirectory + "/" + shadow.image : ""
                width: shadow.size ?? 0
                height: shadow.size ?? 0
                x: groupIcon.x + (groupIcon.width - width) / 2
                y: groupIcon.y + (groupIcon.height - height) / 2 + (shadow.drop ?? 0)
            }
            Image {
                id: groupIcon
                anchors.horizontalCenter: parent.horizontalCenter
                y: parent.height - height / 2 - (overview.looks.group_icon_rise ?? 5)
                width: groupItem.iconSize
                height: groupItem.iconSize
                sourceSize: Qt.size(width * Screen.devicePixelRatio, height * Screen.devicePixelRatio)
                source: overview.iconFor(groupItem.entry)
            }
            OverviewLabel {
                anchors.horizontalCenter: parent.horizontalCenter
                y: groupIcon.y + groupIcon.height + (overview.looks.group_name_gap ?? 4)
                text: ApplicationName.of(groupItem.entry, overview.userChoices) ?? groupItem.modelData.appId
            }
        }
    }
}
