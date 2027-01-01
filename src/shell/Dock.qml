// The dock: application icons on a shelf at the bottom of the screen, with
// shadows, reflections, running lights and separators between groups, and a
// last group for minimised windows and the trash. Looks come from the theme's
// [dock] tables, contents and behaviour from the config's [dock] table.
// DockLayout.js counts up from the screen's bottom; `fromBottom()` gives QML's y.

import QtQuick
import QtCore
import Quickshell
import Quickshell.Wayland
import Quickshell.Io
import Shell.Native
import "ApplicationEntry.js" as ApplicationEntry
import "DockLayout.js" as DockLayout
import "SlabGeometry.js" as SlabGeometry
import "DroppedFiles.js" as DroppedFiles
import "StartProgram.js" as StartProgram
import "ThemeValues.js" as ThemeValues

PanelWindow {
    id: dock

    IconSource {
        id: themeIcons
        choices: dock.choices
    }

    required property var settings

    // The shell's root, which a tile can ask to `run(action)`.
    property var shell: null
    // While raised the dock is above everything, the application grid included.
    property bool raised: false
    // With window reflections the glass is a surface of its own in the
    // overlay layer, and the icons must stay above it there.
    //
    // Keep the dock on the overlay layer so it can reveal above fullscreen
    // windows on bottom-edge hover AND never calls set_layer() mid-switch
    // (reparenting between layers would pull it out of still-surfaces' holder
    // during desktop slides). exclusiveZone is unchanged so Wayfire's grid
    // never takes fullscreen windows out of full screen.
    readonly property bool inOverlay: true
    property var fullScreen: null
    readonly property bool overWindow: fullScreen?.edgesReveal ?? false
    WlrLayershell.layer: WlrLayer.Overlay
    // Lets the compositor tell this surface from the shell's others.
    WlrLayershell.namespace: "mavernix-dock"

    readonly property bool fullscreenApplication: dockDesktops.authoritativeFullscreen
        ? dockDesktops.currentHasFullscreen
        : ToplevelManager.toplevels.values.some(window =>
            window.fullscreen && window.activated
            && window.screens.some(screen => screen.name === dock.screen?.name))
    visible: keepShown.canShow
    KeepShown {
        id: keepShown
        target: dock
    }

    required property var choices
    property var confirmDialog: null
    property var sounds: null

    readonly property var looks: settings.theme.dock
    readonly property var config: settings.config.dock
    readonly property string themeDirectory: settings.theme_directory
    readonly property var previewFrame: settings.theme.desktop?.icons?.preview_frame ?? null


    // Publish shelf geometry as its size, screen or visibility changes.
    // Pause reflection captures during swipes, hide/show animations, and
    // fullscreen spaces so the compositor doesn't re-capture FBOs every frame.
    readonly property bool windowReflections: choices.value("dock", "window_reflections") ?? false
    property bool reflectionsCooling: false
    Timer {
        id: reflectionsResume
        interval: 200
        onTriggered: dock.reflectionsCooling = false
    }
    readonly property bool reflectionsBusy: dockDesktops.swipeActive || dock.holdingSwipeTarget
        || dock.fullscreenApplication || sunkAnim.running
    onReflectionsBusyChanged: {
        if (reflectionsBusy) {
            reflectionsResume.stop()
            reflectionsCooling = true
        } else {
            reflectionsResume.restart()
        }
    }
    readonly property bool reflectionsPaused: reflectionsBusy || reflectionsCooling
    readonly property string reflectedShelf: {
        if (!windowReflections)
            return ""
        if (reflectionsPaused || !dock.visible || dock.sunk >= 1) {
            return JSON.stringify({
                output: dock.screen?.name ?? "",
                x: 0,
                y: 0,
                width: 0,
                height: 0,
                opacity: 0,
                compression: 0.32,
                slant: 0.6,
                face: 4
            })
        }
        return JSON.stringify({
            output: dock.screen?.name ?? "",
            x: Math.round(dock.shelfEdges.left),
            y: Math.round(dock.screen.height - dock.shelfHeight + dock.sunk * dock.hideDistance),
            width: dock.visible && dock.shelfIsSlab ? Math.round(dock.shelfEdges.right - dock.shelfEdges.left) : 0,
            height: dock.visible && dock.sunk < 1 ? Math.round(dock.shelfHeight) : 0,
            opacity: dock.choices.value("dock", "window_reflection_opacity") ?? 0.35,
            compression: dock.choices.value("dock", "window_reflection_compression") ?? 0.32,
            slant: dock.shelfIsSlab
                ? SlabGeometry.endSlant(dock.looks.shelf, dock.shelfEdges.right - dock.shelfEdges.left, dock.shelfHeight)
                : 0.6,
            // A whole number: the compositor reads it as one.
            face: Math.round((dock.looks.shelf.face_height ?? 3) + (dock.looks.shelf.line_height ?? 1))
        })
    }
    // Settle related bindings once per event-loop turn, including during continuous resizing.
    function sendReflectedShelf() {
        if (reflectionBridge.running) reflectionBridge.write(dock.reflectedShelf + "\n")
    }
    onReflectedShelfChanged: Qt.callLater(dock.sendReflectedShelf)
    Process {
        id: reflectionBridge
        command: ["mavernix-dock-geometry"]
        running: dock.windowReflections
        stdinEnabled: true
        onStarted: Qt.callLater(dock.sendReflectedShelf)
    }

    // --- What is in the dock ------------------------------------------------

    // The config's groups of desktop entry IDs, or the user's own once a program
    // has been kept or removed by hand. Running programs in no group join the first.
    readonly property var keptGroups: choices.value("dock", "groups") ?? []

    // --- Dragging a tile ---------------------------------------------------------
    // Tiles can be dragged along the dock or out of it.

    // What is being dragged: { listedAs, iconSource, fromOutside }, or null.
    property var dragged: null
    // Where it would land, counted among all kept tiles along the dock.
    property int dragLanding: 0
    property bool draggedOut: false
    property real dragScreenX: 0
    property real dragScreenY: 0

    // How far above the resting dock a tile must be pulled to leave it, in tile sizes.
    readonly property real outDistanceInTiles: 1

    function entryText(entry) {
        return JSON.stringify(entry)
    }

    readonly property var shownGroups: {
        if (dragged === null) {
            return keptGroups
        }
        const wanted = entryText(dragged.listedAs)
        const groups = keptGroups.map(group => group.filter(entry => entryText(entry) !== wanted))
        if (draggedOut) {
            return groups
        }
        if (groups.length === 0) {
            groups.push([])
        }
        // A file goes among the files and folders, as on the original: into
        // the last group, which a dock of one group gets as a new one.
        if (dragged.dropped ?? false) {
            if (groups.length < 2) {
                groups.push([])
            }
            const before = groups.slice(0, -1).reduce((count, group) => count + group.length, 0)
            const last = groups[groups.length - 1]
            last.splice(Math.max(0, Math.min(dragLanding - before, last.length)), 0, dragged.listedAs)
            return groups
        }
        // At the seam between two groups the tile joins the earlier one.
        let left = dragLanding
        for (let number = 0; number < groups.length; number++) {
            const isLast = number === groups.length - 1
            if (left <= groups[number].length || isLast) {
                groups[number].splice(Math.min(left, groups[number].length), 0, dragged.listedAs)
                break
            }
            left -= groups[number].length
        }
        return groups
    }

    function dragTo(index, windowX, windowY) {
        if (dragged === null) {
            dragged = { listedAs: places[index].listedAs, iconSource: tiles.itemAt(index).iconSource,
                        fromOutside: false }
        }
        followDrag(windowX, windowY)
    }

    // The application grid's own entry (mavernix-app-grid, written by the
    // session's configure-desktop) is kept as the dock's app grid tile, which
    // opens the grid in place: the desktop's own tile if its config has one,
    // the way to put it back once it was taken out.
    readonly property string appGridEntry: "mavernix-app-grid"
    function asShellTile(listedAs) {
        if (listedAs !== appGridEntry) {
            return listedAs
        }
        for (const group of config.groups ?? []) {
            for (const place of group) {
                if (typeof place === "object" && place.shell === "app_grid") {
                    return place
                }
            }
        }
        return { name: "App Grid", icon: "view-app-grid", shell: "app_grid" }
    }

    // Something dragged in from elsewhere, such as a program from the application grid.
    function dragFromOutside(listedAs, iconSource, screenX, screenY) {
        if (dragged === null) {
            dragged = { listedAs: asShellTile(listedAs), iconSource: iconSource, fromOutside: true }
        }
        followDrag(screenX, screenY - (screen.height - height))
    }

    // The dock's window spans the screen's width along its bottom edge.
    function toScreenY(windowY) {
        return screen.height - height + windowY
    }

    function followDrag(windowX, windowY) {
        dragScreenX = windowX
        dragScreenY = toScreenY(windowY)

        const dockTop = height - restingHeight
        draggedOut = windowY < dockTop - outDistanceInTiles * tileSize

        // Count the other kept tiles whose middle is left of the pointer, as
        // they are shown: pushed apart by magnification. (Their resting
        // places put the gap, and the drop, tiles away from the pointer.)
        const wanted = entryText(dragged.listedAs)
        let before = 0
        for (let number = 0; number < places.length; number++) {
            const other = places[number]
            if (other.isSeparator || !other.kept || entryText(other.listedAs) === wanted) {
                continue
            }
            const resting = row.tiles[number]
            const shown = DockLayout.tileEdges(resting.left, resting.width, pushNow)
            if ((shown.left + shown.right) / 2 < windowX) {
                before += 1
            }
        }
        dragLanding = keptIndexAfterShown(before, wanted)
    }

    // Kept entries whose program is not installed have no tile, but stay in
    // keptGroups; the place after the `shownCount`-th shown tile, counted
    // there (without the dragged entry). Counting tiles alone put the drop a
    // tile to the left for every such entry before it.
    function keptIndexAfterShown(shownCount, wanted) {
        const shown = new Set(places.filter(place => place.kept && !place.isSeparator)
                                    .map(place => entryText(place.listedAs)))
        const kept = [].concat(...keptGroups).filter(entry => entryText(entry) !== wanted)
        if (shownCount === 0) {
            return 0
        }
        let seen = 0
        for (let index = 0; index < kept.length; index++) {
            if (shown.has(entryText(kept[index]))) {
                seen += 1
                if (seen === shownCount) {
                    return index + 1
                }
            }
        }
        return kept.length
    }

    function giveUpDrag() {
        dragged = null
        draggedOut = false
    }

    function endDrag() {
        if (dragged === null || dragged.listedAs === null || dragged.listedAs === undefined
                || dragged.listedAs === "__pending_drop__") {
            giveUpDrag()
            return
        }
        const result = shownGroups
        const wasKept = keptGroups.some(group => group.some(
            entry => entryText(entry) === entryText(dragged.listedAs)))
        const out = draggedOut
        // Something from elsewhere let go away from the dock: nothing changes.
        if (out && dragged.fromOutside) {
            giveUpDrag()
            return
        }
        // Start the removal effect before the dragged icon goes, so that the
        // overlay's window is not taken away in between.
        if (out && wasKept) {
            dragOverlay.showRemoval(dragScreenX, dragScreenY)
            if (sounds !== null) {
                sounds.play("dock-item-remove")
            }
        }
        dragged = null
        draggedOut = false
        // A tile that was there only because its program runs changes nothing.
        if (out && !wasKept) {
            return
        }
        choices.set("dock", "groups", result)
    }

    DockDrag {
        id: dragOverlay
        screen: dock.screen
        looks: dock.looks
        themeDirectory: dock.themeDirectory
        iconSource: dock.dragged?.iconSource ?? ""
        iconSize: dock.tileSize - 2 * dock.tileMargin
        pointX: dock.dragScreenX
        pointY: dock.dragScreenY
    }

    // Snapshot of DesktopEntries.applications.values coalesced across one
    // event-loop turn. When Quickshell rescans desktop directories and replaces
    // a shadowed entry ("Replacing old entry"), it removes the old object and
    // inserts the replacement in separate signals; binding `places` directly to
    // `DesktopEntries.applications.values` transiently drops pinned tiles and
    // re-runs their appear animation.
    property var installedApplications: []
    function refreshInstalledApplications() {
        installedApplications = DesktopEntries.applications.values.slice()
    }
    Connections {
        target: DesktopEntries.applications
        function onValuesChanged() {
            Qt.callLater(dock.refreshInstalledApplications)
        }
    }

    readonly property var places: {
        const installed = dock.installedApplications.filter(candidate => candidate !== null && candidate !== undefined)

        // `kept` tells a place kept in the dock from one there only while its
        // program runs; `listedAs` is how the groups name it.
        const groups = []
        const listed = []
        for (const ids of shownGroups) {
            const group = []
            for (const id of ids) {
                if (id === null || id === undefined) {
                    continue
                }
                // A table instead of an ID is a custom tile of the config's making.
                if (typeof id !== "string") {
                    group.push({ isSeparator: false, entry: null, window: null, isTrash: false,
                                 custom: id, kept: true, listedAs: id })
                    continue
                }
                const entry = installed.find(candidate => candidate.id === id)
                if (entry !== undefined) {
                    group.push({ isSeparator: false, entry: entry, window: null, isTrash: false,
                                 kept: true, listedAs: id })
                    listed.push(entry)
                }
            }
            groups.push(group)
        }
        if (groups.length === 0) {
            groups.push([])
        }

        // A running program without a desktop entry still gets a tile, by its
        // windows' app ID; it cannot be kept, having nothing to start again.
        const listedAppIds = []
        for (const window of ToplevelManager.toplevels.values) {
            const entry = ApplicationEntry.of(DesktopEntries, window.appId)
            if (entry !== null && !listed.some(existing => existing.id === entry.id)) {
                groups[0].push({ isSeparator: false, entry: entry, window: null, isTrash: false,
                                 kept: false, listedAs: entry.id })
                listed.push(entry)
            } else if (entry === null && window.appId !== "" && !listedAppIds.includes(window.appId)) {
                groups[0].push({ isSeparator: false, entry: null, window: null, isTrash: false,
                                 kept: false, appId: window.appId })
                listedAppIds.push(window.appId)
            }
        }
        for (const id of Object.keys(launchingEntries)) {
            const entry = installed.find(candidate => candidate.id === id)
            if (entry !== undefined && !listed.some(existing => existing.id === entry.id)) {
                groups[0].push({ isSeparator: false, entry: entry, window: null, isTrash: false,
                                 kept: false, listedAs: entry.id })
                listed.push(entry)
            }
        }

        // last_group_at_end: the config's last group stands with the minimised
        // windows and the trash.
        const endGroup = (config.last_group_at_end ?? false) && groups.length > 1 ? groups.pop() : []

        const result = []
        for (const group of groups) {
            if (group.length === 0) {
                continue
            }
            if (result.length > 0) {
                result.push({ isSeparator: true, entry: null, window: null, isTrash: false })
            }
            for (const place of group) {
                result.push(place)
            }
        }

        const lastGroup = endGroup
        // When minimize_into_app_icon is off, minimised windows get their own
        // tile next to the trash (the original behaviour). When it is on (the
        // default, matching macOS Mavericks), they fold into the application's
        // existing icon instead, so no extra tile is added here.
        if (!minimizeIntoAppIcon) {
            for (const window of minimizedWindows) {
                lastGroup.push({
                    isSeparator: false,
                    entry: ApplicationEntry.of(DesktopEntries, window.appId),
                    window: window,
                    isTrash: false
                })
            }
        }
        if (showsTrash) {
            lastGroup.push({ isSeparator: false, entry: null, window: null, isTrash: true })
        }
        if (lastGroup.length > 0 && result.length > 0) {
            result.push({ isSeparator: true, entry: null, window: null, isTrash: false })
        }
        // Each place gets a stable key, so that the model keeps a place's tile
        // when the row changes and only a really new place gets a new tile.
        const all = result.concat(lastGroup)
        let separatorCount = 0
        for (const place of all) {
            if (place.isSeparator) {
                place.key = "separator " + separatorCount
                separatorCount += 1
            } else if (place.isTrash) {
                place.key = "trash"
            } else if (place.window !== null) {
                place.key = "window " + place.window.appId + " " + place.window.title
                    + " " + sameNamedBefore(place.window)
            } else if ((place.custom ?? null) !== null) {
                place.key = "custom " + JSON.stringify(place.custom)
            } else if ((place.appId ?? "") !== "") {
                place.key = "program " + place.appId
            } else {
                place.key = "entry " + place.entry.id
            }
        }
        return all
    }

    readonly property int endGroupSize:
        (config.last_group_at_end ?? false) && keptGroups.length > 1
            ? keptGroups[keptGroups.length - 1].length : 0

    // Minimised windows in the order they were minimised, so that a new one
    // comes last, before the trash, where the minimise effect takes it. Those
    // already minimised when the shell starts keep the window list's order.
    readonly property var minimizedWindows: {
        const now = ToplevelManager.toplevels.values.filter(window => window.minimized)
        return minimizeOrder.filter(window => now.includes(window))
            .concat(now.filter(window => !minimizeOrder.includes(window)))
    }
    // The order so far. Changed in place, so that it does not compute the row
    // again: the windows' own changes already do.
    readonly property var minimizeOrder: []
    function keepMinimizeOrder() {
        minimizeOrder.splice(0, minimizeOrder.length, ...minimizedWindows)
    }
    onMinimizedWindowsChanged: keepMinimizeOrder()
    Component.onCompleted: {
        refreshInstalledApplications()
        keepMinimizeOrder()
        StartProgram.onStarted(launchListener)
    }

    // --- Minimised windows' pictures ---------------------------------------------
    // With dock.minimized.shows = "picture", a minimised window's tile shows a
    // small picture of the window, with its icon in the corner.

    readonly property var minimizedLooks: looks.minimized ?? ({})
    readonly property bool showsWindowPictures: (minimizedLooks.shows ?? "icon") === "picture"

    WindowPictures {
        id: windowPictures
        folder: Quickshell.env("XDG_RUNTIME_DIR") + "/mavernix/window-pictures"
        // Large enough for the largest icon in device pixels.
        side: Math.round(dock.largestIconSize * (dock.screen?.devicePixelRatio ?? 1))
        badgeShare: dock.minimizedLooks.badge_share ?? 0
        // Taken once the minimise effect is over.
        delayMs: dock.settings.theme.animation?.minimize?.duration_ms ?? 0
    }

    // Tells apart windows with the same application and title.
    function sameNamedBefore(window) {
        const sameNamed = ToplevelManager.toplevels.values.filter(
            other => other.appId === window.appId && other.title === window.title)
        return Math.max(0, sameNamed.indexOf(window))
    }

    function windowPicture(window, entry) {
        // Read so that bindings follow the pictures.
        windowPictures.revision
        return windowPictures.tileFor(window.appId, window.title, sameNamedBefore(window),
                                      themeIcons.nameFor(entry))
    }
    // Brings a minimised window back. The native module switches to its
    // desktop first if needed and restores it when the slide is over.
    function bringBack(window) {
        const slideMs = ((settings.theme.animation ?? ({})).desktop_switch ?? ({})).duration_ms ?? 0
        // false: the compositor does not know the window.
        const taken = windowPictures.bringBack(window.appId, window.title, sameNamedBefore(window), slideMs)
        if (!taken) {
            window.minimized = false
            window.activate()
        }
    }

    function windowPictureComing(window) {
        windowPictures.revision
        return windowPictures.isComing(window.appId, window.title, sameNamedBefore(window))
    }

    // The theme's own picture for an icon name (dock.icons), else the icon
    // theme's, else the icon named `fallback` if one is given.
    function iconPicture(name, fallback) {
        const own = (looks.icons ?? ({}))[name]
        if (own !== undefined) {
            return "file://" + themeDirectory + "/" + own
        }
        return themeIcons.path(name, fallback)
    }

    // --- Things dropped onto the dock ----------------------------------------------
    // Dropped folders and files are kept in the dock's last group, beside the trash.

    FileKind {
        id: fileKinds
    }

    // The folders the dock's own menu (on the divider) offers to add: the
    // folder of all programs, then the home folder and its usual folders,
    // where the user's folder settings (user-dirs) put them and named as
    // they are there. Each with whether the dock already keeps it.
    readonly property var addableFolders: {
        const kept = [].concat(...keptGroups)
        const choices = [{ label: words.programs_folder ?? "Programs",
                           place: { name: words.programs_folder ?? "Programs", icon: "folder-applications",
                                    programs: true, view: "grid" } }]
        const home = Quickshell.env("HOME")
        const usual = [
            [StandardPaths.HomeLocation, "user-home"],
            [StandardPaths.DesktopLocation, "user-desktop"],
            [StandardPaths.DocumentsLocation, "folder-documents"],
            [StandardPaths.DownloadLocation, "folder-download"],
            [StandardPaths.PicturesLocation, "folder-pictures"],
            [StandardPaths.MusicLocation, "folder-music"],
        ]
        for (const [location, icon] of usual) {
            const path = decodeURIComponent(StandardPaths.writableLocation(location).toString().replace("file://", ""))
            // Left out: a folder that is not there, and one the user-dirs
            // leave at the home folder (not one of its own).
            if (path === "" || !fileKinds.isFolder(path)
                || (location !== StandardPaths.HomeLocation && path === home)) {
                continue
            }
            const place = droppedEntry(path)
            place.icon = icon
            if (location === StandardPaths.HomeLocation) {
                place.name = words.home_folder ?? "Home"
                place.folder = "~"
            }
            choices.push({ label: place.name, place: place })
        }
        for (const choice of choices) {
            choice.kept = kept.some(entry => typeof entry === "object"
                && (choice.place.programs ? folders.isProgramFolder(entry)
                                          : entry.folder !== undefined && entry.folder === choice.place.folder))
        }
        return choices
    }

    // Puts a folder among the folders, beside the trash: into the last group,
    // which a dock of one group gets as a new one.
    function addFolder(place) {
        const groups = keptGroups.map(group => group.slice())
        if (groups.length < 2) {
            groups.push([])
        }
        groups[groups.length - 1].push(place)
        choices.set("dock", "groups", groups)
    }

    function droppedEntry(path) {
        const trimmed = path.endsWith("/") ? path.slice(0, -1) : path
        const name = trimmed.substring(trimmed.lastIndexOf("/") + 1)
        // Home paths are written with "~", as the config writes them.
        const home = Quickshell.env("HOME")
        const written = trimmed.startsWith(home + "/") ? "~" + trimmed.substring(home.length) : trimmed

        // A directory of desktop entries becomes the folder of all programs,
        // as the original's Applications folder does when dragged in.
        if (folders.isProgramDirectory(trimmed)) {
            return { name: words.programs_folder ?? "Programs", icon: "folder-applications",
                     programs: true, view: "grid" }
        }
        if (fileKinds.isFolder(trimmed)) {
            return { name: name, icon: "folder", folder: written,
                     view: config.new_folder_view ?? "grid", order: "name" }
        }
        const icons = fileKinds.iconsFor(trimmed)
        const icon = themeIcons.find(icons.icon) !== "" ? icons.icon : icons.genericIcon
        return { name: name, icon: icon,
                 command: (config.open_command ?? ["gio", "open"]).concat([trimmed]) }
    }

    // Empties the trash with [dock] trash_empty, asking first unless the user
    // turned that off (dock.confirm_empty_trash).
    function emptyTrash() {
        if (config.trash_empty === undefined || trashIsEmpty) {
            return
        }
        const asksFirst = choices.value("dock", "confirm_empty_trash") ?? true
        if (confirmDialog !== null && asksFirst) {
            confirmDialog.run(config.trash_empty)
        } else {
            Quickshell.execDetached(config.trash_empty.command)
        }
    }

    // Keeps files and folders in the last group, skipping those already there.
    // Other programs ask for this through shell.qml ("dock").
    function keepPaths(paths) {
        const groups = keptGroups.map(group => group.slice())
        if (groups.length < 2) {
            groups.push([])
        }
        const lastGroup = groups[groups.length - 1]

        let added = false
        for (const path of paths) {
            const entry = droppedEntry(path)
            if (!lastGroup.some(kept => entryText(kept) === entryText(entry))) {
                lastGroup.push(entry)
                added = true
            }
        }
        if (added) {
            choices.set("dock", "groups", groups)
        }
    }

    // Files held over the trash: its name shows, as under the pointer.
    property bool dropOverTrash: false

    DropArea {
        anchors.fill: parent
        // No `keys`: with them a drag from another program is never let in.

        // While files are held over the dock, part the tiles if dropped onto the
        // dock body (outside the trash). Never call DroppedFiles.paths() here:
        // reading drag data on every move over Wayland can freeze the source app.
        function follow(drag, onEnter) {
            if (!DroppedFiles.canDrop(drag)) {
                if (onEnter) {
                    drag.accepted = false
                }
                return
            }
            dock.dropOverTrash = dock.overTrash(drag.x)
            if (dock.dropOverTrash) {
                if (dock.dragged?.dropped ?? false) {
                    dock.giveUpDrag()
                }
                return
            }
            if (dock.dragged === null) {
                dock.dragged = { listedAs: "__pending_drop__", iconSource: "", fromOutside: true,
                                 dropped: true }
            }
            if (dock.dragged.dropped ?? false) {
                dock.followDrag(drag.x, drag.y)
            }
        }

        onEntered: drag => follow(drag, true)
        onPositionChanged: drag => follow(drag, false)
        onExited: {
            dock.dropOverTrash = false
            if (dock.dragged?.dropped ?? false) {
                dock.giveUpDrag()
            }
        }
        onDropped: drop => {
            dock.dropOverTrash = false
            const paths = DroppedFiles.paths(drop)
            if (paths.length === 0) {
                if (dock.dragged?.dropped ?? false) {
                    dock.giveUpDrag()
                }
                drop.accepted = false
                return
            }
            // Onto the trash, files go there; anywhere else they are kept.
            if (dock.overTrash(drop.x)) {
                dock.trashDropped(paths)
                drop.accept(Qt.MoveAction)
            } else if ((dock.dragged?.dropped ?? false) && !dock.draggedOut && paths.length === 1) {
                dock.dragged.listedAs = dock.droppedEntry(paths[0])
                dock.endDrag()
                drop.accept(Qt.LinkAction)
            } else {
                // Let go above the gap: kept at the end, as before.
                if (dock.dragged?.dropped ?? false) {
                    dock.giveUpDrag()
                }
                dock.keepPaths(paths)
                drop.accept(Qt.LinkAction)
            }
        }
    }

    function overTrash(x) {
        const index = places.findIndex(place => place.isTrash)
        const tile = index >= 0 ? tileAt(index) : null
        if (tile === null) {
            return false
        }
        const left = tile.mapToItem(null, 0, 0).x
        return x >= left && x <= left + tile.width
    }

    // Moves dropped files to the trash with [dock] trash_drop_command, which
    // gets the paths appended; does nothing without it.
    function trashDropped(paths) {
        const command = config.trash_drop_command ?? []
        if (command.length > 0 && paths.length > 0) {
            Quickshell.execDetached(command.concat(paths))
        }
    }

    // --- The trash ----------------------------------------------------------------
    readonly property bool showsTrash: config.trash ?? false
    // [dock] minimize_into_app_icon: minimised windows disappear into their
    // application's icon instead of becoming their own tile next to the trash.
    // Off by default, as on macOS ("Minimize windows into application icon").
    readonly property bool minimizeIntoAppIcon:
        choices?.value("dock", "minimize_into_app_icon") ?? (config.minimize_into_app_icon ?? false)

    readonly property string trashFolder:
        (Quickshell.env("XDG_DATA_HOME") || (Quickshell.env("HOME") + "/.local/share")) + "/Trash/files"
    FolderWatch {
        id: trashContents
        path: dock.trashFolder
    }
    readonly property bool trashIsEmpty: trashContents.empty
    onTrashIsEmptyChanged: {
        if (trashIsEmpty && settled && sounds !== null) {
            sounds.play("trash-empty")
        }
    }

    readonly property string trashPicture: {
        const looks = dock.looks.trash ?? {}
        const image = trashIsEmpty ? looks.empty_image : looks.full_image
        if (image !== undefined) {
            return "file://" + themeDirectory + "/" + image
        }
        return themeIcons.path(trashIsEmpty ? (looks.empty_icon ?? "user-trash")
                                                : (looks.full_icon ?? "user-trash-full"))
    }

    readonly property var placeWidths: places.map(
        place => place.isSeparator ? looks.separator.width : 1)
    readonly property real rowUnits: placeWidths.reduce((sum, width) => sum + width, 0)

    // --- Telling the compositor where windows minimise to ----------------------
    // The minimise effect needs each window's target rectangle on the dock: its
    // tile's icon, or for a window not minimised, where its new tile would appear.

    // The row with one more minimised window: its widths and the new tile's
    // index. A separator comes with it if the last group does not exist yet.
    readonly property var rowWithOneMore: {
        const widths = placeWidths.slice()
        const lastGroupExists = minimizedWindows.length > 0 && !minimizeIntoAppIcon || showsTrash || endGroupSize > 0
        const insertAt = showsTrash ? widths.length - 1 : widths.length
        if (!lastGroupExists && widths.length > 0) {
            widths.push(looks.separator.width)
            widths.push(1)
            return { widths: widths, newTile: widths.length - 1 }
        }
        widths.splice(insertAt, 0, 1)
        return { widths: widths, newTile: insertAt }
    }

    function iconRectangle(restingTile) {
        const left = Math.floor(restingTile.left + 0.5)
        const size = Math.floor(restingTile.width + 0.5) - 2 * tileMargin
        return Qt.rect(left + tileMargin, fromBottom(base, size), size, size)
    }

    function tellWindowPlaces() {
        const units = rowWithOneMore.widths.reduce((sum, width) => sum + width, 0)
        const futureTileSize = DockLayout.fittingTileSize(looks, wantedTileSize, units, width)
        const futureRow = DockLayout.row(looks, rowWithOneMore.widths, futureTileSize, width)
        const futureTile = futureRow.tiles[rowWithOneMore.newTile]

        for (const window of ToplevelManager.toplevels.values) {
            let tile = undefined
            if (minimizeIntoAppIcon) {
                // The compositor reads the minimize hint the moment the Genie
                // animation fires — before QML reacts to window.minimized
                // changing. So the hint must be pre-set to the app's icon for
                // every window, not only after it is already minimised.
                const appEntry = ApplicationEntry.of(DesktopEntries, window.appId)
                const appIndex = places.findIndex(place =>
                    !place.isSeparator && !place.isTrash && place.window === null &&
                    ((appEntry !== null && place.entry === appEntry) ||
                     (appEntry === null && window.appId !== "" && (place.appId ?? "") === window.appId)))
                if (appIndex >= 0) {
                    tile = row.tiles[appIndex]
                }
            }
            if (tile === undefined) {
                const index = places.findIndex(place => place.window === window)
                tile = index >= 0 ? row.tiles[index] : futureTile
            }
            if (tile === undefined) {
                continue
            }
            // Before the dock has its width a tile can be narrower than its margins.
            // A negative rectangle is a protocol error and the compositor disconnects
            // the shell, so it is skipped; the row changes again once the width is known.
            const rectangle = iconRectangle(tile)
            if (rectangle.width <= 0 || rectangle.height <= 0) {
                continue
            }
            window.setRectangle(dock, rectangle)
        }
    }

    readonly property int windowCount: ToplevelManager.toplevels.values.length
    // Later, not at once, for two reasons:
    // - At once, rowWithOneMore can still be the old row's: QML may tell `row`
    //   of a change before it tells rowWithOneMore. A window minimised or
    //   brought back then gave the others a place half a tile off, and the
    //   minimise effect missed the new tile.
    // - When a window closes, Quickshell (0.3.2) lets go of its handle first,
    //   then says so and clears the active window, and only then takes it off
    //   its list. A row changed meanwhile would hand the closing window a
    //   rectangle, and that crashes the shell.
    // Later, everything has settled. callLater also folds many changes into one call.
    onRowChanged: Qt.callLater(dock.tellWindowPlaces)
    onWindowCountChanged: Qt.callLater(dock.tellWindowPlaces)
    onMinimizeIntoAppIconChanged: Qt.callLater(dock.tellWindowPlaces)

    // --- Sizes ------------------------------------------------------------------

    readonly property int tileMargin: looks.tile_margin

    // The icon size: the user's (from dragging a separator), else the config's
    // or theme's. draggedIconSize is the size during such a drag, 0 otherwise.
    property real draggedIconSize: 0
    readonly property var sizeWishes: {
        const chosen = draggedIconSize > 0 ? draggedIconSize : choices.value("dock", "icon_size")
        return chosen !== undefined ? { icon_size: chosen } : {}
    }
    readonly property real smallestIconSize: looks.smallest_icon_size ?? 16
    readonly property real largestIconSize: looks.largest_icon_size

    function resizeTo(iconSize) {
        if (draggedIconSize === 0) {
            heldRestingHeight = restingHeight
        }
        draggedIconSize = Math.max(smallestIconSize, Math.min(largestIconSize, Math.round(iconSize)))
    }
    function endResize() {
        if (draggedIconSize > 0) {
            choices.set("dock", "icon_size", draggedIconSize)
            draggedIconSize = 0
        }
    }

    readonly property real wantedTileSize:
        DockLayout.iconSize(looks, sizeWishes, screen.height) + 2 * tileMargin
    readonly property real tileSize:
        DockLayout.fittingTileSize(looks, wantedTileSize, rowUnits, width)

    // Space between the screen's edge and the line the tiles stand on.
    readonly property int base: DockLayout.sized(looks.base, tileSize)
    readonly property int shelfHeight:
        Math.trunc(base + looks.shelf.height_above_base[0] * tileSize + looks.shelf.height_above_base[1])
    readonly property bool shelfIsSlab: looks.shelf.shape === "slab"

    // --- Magnification ----------------------------------------------------------

    readonly property bool magnificationWanted: choices.value("dock", "magnification") ?? false
    readonly property bool magnifies: magnificationWanted && largestTileSize > tileSize
    readonly property real largestTileSize:
        (choices.value("dock", "largest_icon_size") ?? looks.largest_icon_size) + 2 * tileMargin

    // 0 to 1. Ramps over a + b * ln(1 + change / 2) ms, with [a, b] the theme's
    // magnification_ramp_ms and change the pointed tile's size change in px.
    property real magnificationRamp: 0
    readonly property real magnificationTarget:
        (magnifies && draggedIconSize === 0 && (pointerInside || menuHoldsPointer)) ? 1 : 0
    onMagnificationTargetChanged: {
        const sizeNow = tileSize + (largestTileSize - tileSize) * magnificationRamp
        const sizeThen = tileSize + (largestTileSize - tileSize) * magnificationTarget
        const timing = looks.magnification_ramp_ms
        rampAnimation.duration = Math.floor(timing[0] + timing[1] * Math.log(1 + 0.5 * Math.abs(sizeThen - sizeNow)))
        rampAnimation.to = magnificationTarget
        rampAnimation.restart()
    }
    NumberAnimation {
        id: rampAnimation
        target: dock
        property: "magnificationRamp"
        easing.type: Easing.InOutSine
    }

    // --- The row ------------------------------------------------------------------
    // `row` is where tiles rest; what is shown slides there when the row
    // changes, and magnification pushes tiles apart around the pointer.

    readonly property var row: DockLayout.row(looks, placeWidths, tileSize, width)

    readonly property var pushNow: DockLayout.pushNow(
        looks, tileSize, row.start, row.end,
        pointerAlongDock, (largestTileSize - tileSize) * magnificationRamp)

    // Nothing slides while the dock is first being put together.
    property bool settled: false
    Timer {
        interval: 1000
        running: true
        onTriggered: dock.settled = true
    }

    // ...nor while resized by hand: sizes and places change together at every
    // step, and sliding places would lag behind the sizes.
    readonly property bool slides: settled && draggedIconSize === 0

    component Slide: NumberAnimation {
        duration: dock.looks.tile_slide_ms
        easing.type: Easing.InOutSine
    }

    property real shownRowStart: row.start
    property real shownRowEnd: row.end
    Behavior on shownRowStart {
        enabled: dock.slides
        Slide {}
    }
    Behavior on shownRowEnd {
        enabled: dock.slides
        Slide {}
    }

    readonly property var shelfEdges:
        DockLayout.shelfEdges(looks, tileSize, shownRowStart, shownRowEnd, pushNow)

    // The model holds the places' keys, not the places: it matches entries by
    // identity, and every row change makes all places anew, which would hand
    // tiles the wrong contents. A tile looks its place up by key (placeOf).
    ScriptModel {
        id: placeModel
        values: dock.places.map(place => place.key)
    }
    readonly property var placesByKey: {
        const byKey = {}
        for (const place of places) {
            byKey[place.key] = place
        }
        return byKey
    }
    readonly property var noPlace: ({ isSeparator: true, entry: null, window: null, isTrash: false })
    function placeOf(key) {
        return placesByKey[key] ?? noPlace
    }

    // The tile at a place, for the other layers. Through tilesRevision they ask
    // again whenever a tile comes or goes: a layer's item may be made first.
    property int tilesRevision: 0
    function tileAt(index) {
        tilesRevision
        return tiles.itemAt(index)
    }
    // The same by key, which a layer's item keeps when the row is reordered.
    // By index it would ask while the tiles are still in their old order, as
    // the layers hear of the move first, and would keep the wrong tile.
    function tileOf(key) {
        tilesRevision
        for (let number = 0; number < tiles.count; number++) {
            const tile = tiles.itemAt(number)
            if (tile !== null && tile.modelData === key) {
                return tile
            }
        }
        return null
    }

    // --- The window ---------------------------------------------------------------

    anchors {
        left: true
        right: true
        bottom: true
    }

    // Always as high as the tallest tile at the top of its bounce, so resizing
    // by hand never resizes the window: that made the drag uneven, as shell and
    // compositor briefly disagree about the window's top. The window is clear
    // and only the mask takes the pointer, so the spare height costs nothing.
    readonly property real tallestTile: largestIconSize + 2 * tileMargin
    readonly property real bounceRoom: DockLayout.sized(looks.launch_bounce.height, tallestTile) + 1
    readonly property real labelRoom: looks.label !== undefined
        ? looks.label.gap + looks.label.pointer_height + looks.label.height : 0
    // The base line rises a little with tile size; the largest tile's is taken.
    readonly property real roomBase: DockLayout.sized(looks.base, tallestTile)
    implicitHeight: roomBase + tallestTile + bounceRoom + labelRoom + looks.headroom

    // Windows keep clear of the resting dock only, and during a resize by
    // hand they keep the height from its start.
    readonly property real restingHeight: base + tileSize + looks.headroom
    // Travel far enough to clear shelfHeight (which can exceed restingHeight
    // by 1-2px due to borders/padding) and any subpixel rounding so zero pixels
    // peek above the screen edge when sunk.
    readonly property real hideDistance: Math.ceil(Math.max(restingHeight, shelfHeight)) + 2
    property real heldRestingHeight: 0
    exclusiveZone: hidesItself ? 0 : (draggedIconSize > 0 ? heldRestingHeight : restingHeight)

    // --- Hiding ----------------------------------------------------------------------
    // With [dock] autohide or a fullscreen window, the dock sinks below the
    // screen's edge until the pointer reaches it; waits and motion are the
    // theme's [animation.dock_hide].
    property bool switchingScreen: false
    property bool screenJustSwitched: false
    onSwitchingScreenChanged: {
        if (!switchingScreen) {
            screenJustSwitched = true
        }
    }
    onScreenChanged: {
        if (switchingScreen) {
            sunkAnim.stop()
            dock.sunk = 1.0
            dock.sunkTarget = 1.0
        }
    }

    Desktops {
        id: dockDesktops
        screenName: dock.screen?.name ?? ""
    }

    readonly property bool hidesItself: choices.value("dock", "autohide") ?? false
    readonly property var hideMotion: (settings.theme.animation ?? ({})).dock_hide ?? ({})
    property bool wasFullscreen: false
    property bool fullscreenTransitioning: false
    onFullscreenApplicationChanged: {
        wasFullscreen = !fullscreenApplication
        if (dockDesktops.swipeActive || dock.holdingSwipeTarget) {
            return
        }
        // keptInView has not re-evaluated yet inside this handler in Qt 6, so
        // mark the transition so onKeptInViewChanged acts immediately instead
        // of starting comingOrGoing (hide_delay_ms).
        fullscreenTransitioning = true
        Qt.callLater(() => {
            dock.fullscreenTransitioning = false
            if (!dockDesktops.swipeActive && !dock.holdingSwipeTarget) {
                comingOrGoing.stop()
                dock.inView = dock.keptInView
            }
        })
    }
    // What keeps the dock in view: the pointer, a menu or folder, a drag, a
    // resize, or the shell raising it.
    readonly property bool keptInView: !switchingScreen && ((!hidesItself && !fullscreenApplication)
        || pointerInside || atScreenEdge.hovered || edgeMouse.containsMouse
        || menuIndex >= 0 || folderIndex >= 0 || dragged !== null || draggedIconSize > 0 || raised)
    property bool inView: true
    onKeptInViewChanged: {
        if (dockDesktops.swipeActive || dock.holdingSwipeTarget) {
            return
        }
        if (switchingScreen || screenJustSwitched || wasFullscreen || fullscreenTransitioning) {
            comingOrGoing.stop()
            dock.inView = dock.keptInView
            screenJustSwitched = false
            wasFullscreen = false
            fullscreenTransitioning = false
            return
        }
        comingOrGoing.interval = keptInView ? (hideMotion.show_delay_ms ?? 0) : (hideMotion.hide_delay_ms ?? 0)
        comingOrGoing.restart()
    }
    Timer {
        id: comingOrGoing
        onTriggered: dock.inView = dock.keptInView
    }
    // 0 in view, 1 out of sight. Driven imperatively (never via a toggled
    // Behavior binding) so it always starts from the exact current position
    // and can never jump or pop up/down at the end of a swipe.
    property real sunk: 0
    property real sunkTarget: 0
    property bool holdingSwipeTarget: false
    property real swipeStartSunk: -1
    property int swipeOriginDesktop: -1
    property double swipeStartMs: 0
    Timer {
        id: postSwipeHold
        interval: 600
        onTriggered: {
            dock.holdingSwipeTarget = false
            comingOrGoing.stop()
            dock.inView = dock.keptInView
            dock.animateSunkTo(dock.inView ? 0.0 : 1.0, false)
        }
    }
    NumberAnimation {
        id: sunkAnim
        target: dock
        property: "sunk"
        easing.type: Easing.OutCubic
    }
    function animateSunkTo(target, fromSwipe) {
        if (Math.abs(dock.sunk - target) < 0.002) {
            sunkAnim.stop()
            dock.sunk = target
            dock.sunkTarget = target
            return
        }
        if (sunkAnim.running && Math.abs(dock.sunkTarget - target) < 0.002) {
            return
        }
        dock.sunkTarget = target
        sunkAnim.stop()
        sunkAnim.from = dock.sunk
        sunkAnim.to = target
        sunkAnim.duration = fromSwipe
            ? Math.max(dock.hideMotion.duration_ms ?? 220, 260)
            : ((dock.fullscreenApplication || dock.wasFullscreen)
                ? Math.max(dock.hideMotion.duration_ms ?? 220, 380)
                : (dock.hideMotion.duration_ms ?? 220))
        sunkAnim.easing.type = (fromSwipe || dock.fullscreenApplication || dock.wasFullscreen)
            ? Easing.OutCubic
            : ThemeValues.easing(dock.hideMotion.curve ?? "ease-in-out")
        sunkAnim.start()
    }
    onInViewChanged: {
        if (dockDesktops.swipeActive || dock.holdingSwipeTarget) {
            return
        }
        dock.animateSunkTo(inView ? 0.0 : 1.0, false)
    }
    Connections {
        target: dockDesktops
        function onSwipeChanged() {
            if (dockDesktops.swipeActive) {
                if (dock.swipeStartSunk < 0) {
                    dock.swipeStartSunk = dockDesktops.swipeDockSunk >= 0.5 ? 1.0 : 0.0
                    dock.swipeOriginDesktop = dockDesktops.current
                    dock.swipeStartMs = Date.now()
                }
                sunkAnim.stop()
                postSwipeHold.stop()
                comingOrGoing.stop()
                dock.holdingSwipeTarget = false
                dock.sunk = dockDesktops.swipeDockSunk
                dock.sunkTarget = dockDesktops.swipeDockSunk
            } else if (dockDesktops.swipeDockSunk >= 0.0) {
                let target
                if (dockDesktops.swipeDockTarget >= 0.0) {
                    target = dockDesktops.swipeDockTarget
                } else {
                    const elapsed = Date.now() - dock.swipeStartMs
                    const start = dock.swipeStartSunk >= 0 ? dock.swipeStartSunk : (dock.sunk >= 0.5 ? 1.0 : 0.0)
                    const delta = dockDesktops.swipeDockSunk - start
                    if (elapsed < 220 && Math.abs(delta) > 0.06) {
                        target = delta > 0 ? 1.0 : 0.0
                    } else {
                        target = dockDesktops.swipeDockSunk >= 0.35 ? 1.0 : 0.0
                    }
                }
                dock.swipeStartSunk = -1
                dock.holdingSwipeTarget = true
                dock.inView = (target < 0.5)
                dock.animateSunkTo(target, true)
                postSwipeHold.restart()
            }
        }
        function onFullscreenStateChanged() {
            if (!dockDesktops.swipeActive && dock.holdingSwipeTarget
                    && dockDesktops.current !== dock.swipeOriginDesktop) {
                const realTarget = dockDesktops.currentHasFullscreen ? 1.0 : 0.0
                const currentTarget = dock.inView ? 0.0 : 1.0
                if (Math.abs(currentTarget - realTarget) > 0.05) {
                    postSwipeHold.stop()
                    dock.holdingSwipeTarget = false
                    comingOrGoing.stop()
                    dock.inView = (realTarget < 0.5)
                    dock.animateSunkTo(realTarget, true)
                }
            }
        }
        function onSwipeSettled() {
            if (!dockDesktops.swipeActive && dock.holdingSwipeTarget) {
                const realTarget = dockDesktops.currentHasFullscreen ? 1.0 : 0.0
                const currentTarget = dock.inView ? 0.0 : 1.0
                if (Math.abs(currentTarget - realTarget) > 0.05) {
                    postSwipeHold.stop()
                    dock.holdingSwipeTarget = false
                    comingOrGoing.stop()
                    dock.inView = (realTarget < 0.5)
                    dock.animateSunkTo(realTarget, true)
                } else if (!sunkAnim.running) {
                    postSwipeHold.stop()
                    dock.holdingSwipeTarget = false
                    dock.inView = dock.keptInView
                }
            }
        }
    }
    // The contents move down, not the window: moving the window by a negative
    // margin goes through the compositor at every step and comes out jerky.
    Binding {
        target: dock.contentItem
        property: "y"
        value: dock.sunk * dock.hideDistance
    }

    Item {
        id: screenEdge
        readonly property real rows: 4
        width: parent.width
        height: rows
        y: parent.height - dock.sunk * dock.hideDistance - rows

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

    // The window spans the screen's width but is clear; only the shelf and icons
    // take the pointer, so whatever is behind the room above stays in reach.
    color: "transparent"
    // A sunk dock takes the pointer only on the screen's last rows. Once it
    // starts rising, combine pointerArea with screenEdge so triggering from a
    // bottom corner stays alive and moving up onto an icon never slips off.
    Region {
        id: edgeMask
        x: 0
        y: dock.height - screenEdge.rows
        width: dock.width
        height: screenEdge.rows
    }
    Region {
        id: activeMask
        x: Math.floor(pointerArea.x)
        y: Math.floor(dock.height - pointerArea.height)
        width: Math.ceil(pointerArea.width)
        height: Math.ceil(pointerArea.height)
        Region {
            x: 0
            y: dock.height - screenEdge.rows
            width: dock.width
            height: screenEdge.rows
            intersection: Intersection.Combine
        }
    }
    mask: (!dock.inView && dock.sunk >= 0.99) ? edgeMask : activeMask

    // The pointer's x in window coordinates, not the watching item's: that item
    // moves with the shelf's end as icons grow.
    property real trackedPointerX: 0
    readonly property bool pointerInside: pointer.hovered || pointerFallback.containsMouse
    readonly property real pointerX: pointer.hovered
        ? pointer.point.scenePosition.x
        : trackedPointerX

    // What a tile opens is got ready only once the pointer rests on it, not
    // as the pointer passes over it: getting the application grid or a
    // folder's window ready holds up the dock's frames, which showed as
    // magnification stuttering past Launchpad and folders.
    Timer {
        id: pointerRests
        interval: 100
        onTriggered: {
            if (dock.labelledTile?.hovered ?? false) {
                dock.labelledTile.getReady()
            }
        }
    }
    onPointerXChanged: pointerRests.restart()

    // While a menu is open the pointer's place is held (heldPointer, -1 for none),
    // so an enlarged icon does not shrink away from under its menu.
    property real heldPointer: -1
    readonly property bool menuHoldsPointer: (menuIndex >= 0 || folderIndex >= 0) && heldPointer >= 0
    readonly property real pointerAlongDock: menuHoldsPointer ? heldPointer : pointerX

    function fromBottom(bottom, itemHeight) {
        return height - bottom - itemHeight
    }

    // Passive hover fallback behind tiles and separators so Qt 6 Wayland still
    // reports hover entry after mask/surface changes without stealing clicks or
    // overriding separator cursors.
    MouseArea {
        id: pointerFallback
        x: pointerArea.x
        y: pointerArea.y
        width: pointerArea.width
        height: pointerArea.height
        z: -1
        hoverEnabled: true
        acceptedButtons: Qt.NoButton
        onPositionChanged: mouse => {
            dock.trackedPointerX = pointerArea.x + mouse.x
        }
    }

    Item {
        id: pointerArea
        x: dock.shelfEdges.left
        width: dock.shelfEdges.right - dock.shelfEdges.left
        height: dock.restingHeight + (dock.largestTileSize - dock.tileSize) * dock.magnificationRamp
        y: parent.height - height
        // Above the tiles so it always hears the pointer; presses still reach them.
        z: 1

        HoverHandler {
            id: pointer
            onPointChanged: {
                if (hovered) {
                    dock.trackedPointerX = point.scenePosition.x
                }
            }
        }

        // Follows and ends a tile's drag. The tile cannot: a non-running program's
        // tile pulled out of the dock loses its place and is destroyed while the
        // button is still held. This only watches; the press still goes to the tile.
        PointHandler {
            id: dragEnd
            acceptedButtons: Qt.LeftButton
            onPointChanged: {
                if (active && dock.dragged !== null && !dock.dragged.fromOutside) {
                    dock.followDrag(point.scenePosition.x, point.scenePosition.y)
                }
            }
            onActiveChanged: {
                if (!active) {
                    dock.endDrag()
                }
            }
        }
    }

    // --- Layers, from the lowest to the highest -----------------------------------

    Repeater {
        model: dock.windowReflections ? null : placeModel
        DockIconEffect {
            drawnWidth: dock.largestIconSize
            required property int index
            required property string modelData
            readonly property var place: dock.placeOf(modelData)
            readonly property var tile: dock.tileOf(modelData)

            visible: !place.isSeparator && dock.looks.icon_shadow !== undefined
            iconSource: tile?.iconSource ?? ""
            stackEntries: tile?.shownStackEntries ?? []
            icons: themeIcons
            previewFrame: dock.previewFrame
            tint: dock.looks.icon_shadow?.color ?? "#00000000"
            opacity: tile?.shownShare ?? 1
            blurRadius: dock.looks.icon_shadow?.blur ?? 0

            x: tile?.iconX ?? 0
            width: tile?.iconSize ?? 0
            y: dock.fromBottom(dock.base + (tile?.lift ?? 0) + (dock.looks.icon_shadow?.raise ?? 0), height)
        }
    }

    readonly property real shelfOpacity: Math.max(0.15, Math.min(1, dock.choices.value("blur", "dock_opacity")
        ?? dock.settings.theme.blur?.dock_opacity ?? 1))

    Loader {
        id: shelf
        visible: !dock.windowReflections
        // The shelf's finish is independent of the menu bar's translucency.
        opacity: dock.shelfIsSlab ? 1 : dock.shelfOpacity
        x: dock.shelfEdges.left
        width: dock.shelfEdges.right - dock.shelfEdges.left
        height: dock.shelfHeight
        y: dock.fromBottom(0, height)
        sourceComponent: dock.shelfIsSlab ? slabShelf : boxShelf
    }

    // The glass has its own surface so native reflections can be painted
    // above it while the original icon, shadow and icon-reflection layers stay above both.
    PanelWindow {
        id: glassWindow
        screen: dock.screen
        anchors { left: true; right: true; bottom: true }
        implicitHeight: dock.looks.icon_shadow !== undefined ? dock.height : dock.shelfHeight
        exclusionMode: ExclusionMode.Ignore
        WlrLayershell.namespace: "mavernix-dock-shelf"
        WlrLayershell.layer: WlrLayer.Overlay
        color: "transparent"
        mask: Region {}
        // Keep mapped so still-surfaces holds the shelf alongside the icons during fullscreen swipes.
        visible: dock.visible && dock.windowReflections && dock.inOverlay && glassKeepShown.canShow
        KeepShown { id: glassKeepShown; target: glassWindow }
        Binding {
            target: glassWindow.contentItem
            property: "y"
            value: dock.sunk * dock.hideDistance
        }
        Repeater {
            model: placeModel
            DockIconEffect {
                drawnWidth: dock.largestIconSize
                required property int index
                required property string modelData
                readonly property var place: dock.placeOf(modelData)
                readonly property var tile: dock.tileOf(modelData)

                visible: !place.isSeparator && dock.looks.icon_shadow !== undefined && dock.sunk < 0.999
                iconSource: tile?.iconSource ?? ""
                stackEntries: tile?.shownStackEntries ?? []
                icons: themeIcons
                previewFrame: dock.previewFrame
                tint: dock.looks.icon_shadow?.color ?? "#00000000"
                opacity: tile?.shownShare ?? 1
                blurRadius: dock.looks.icon_shadow?.blur ?? 0

                x: tile?.iconX ?? 0
                width: tile?.iconSize ?? 0
                y: dock.fromBottom(dock.base + (tile?.lift ?? 0) + (dock.looks.icon_shadow?.raise ?? 0), height)
            }
        }

        Loader {
            visible: dock.sunk < 0.999
            x: dock.shelfEdges.left
            width: dock.shelfEdges.right - dock.shelfEdges.left
            height: dock.shelfHeight
            y: glassWindow.height - height
            opacity: shelf.opacity
            sourceComponent: dock.shelfIsSlab ? slabShelf : boxShelf
        }
    }

    Component {
        id: slabShelf
        SlabShelf {
            themeDirectory: dock.themeDirectory
            surfaceOpacity: dock.shelfOpacity
            looks: Object.assign({}, dock.looks.shelf, {
                back_outline: dock.choices.value("dock", "rear_outline") ?? dock.looks.shelf.back_outline ?? true
            })
        }
    }

    Component {
        id: boxShelf
        Item {
            readonly property bool flatBottom: dock.looks.shelf.flat_bottom ?? false
            clip: flatBottom
            Fill {
                anchors.fill: parent
                anchors.bottomMargin: flatBottom ? -(dock.looks.shelf.background?.radius ?? 0) : 0
                fill: dock.looks.shelf.background
                themeDirectory: dock.themeDirectory
            }
        }
    }

    Repeater {
        model: placeModel
        Item {
            id: separator
            required property int index
            required property string modelData
            readonly property var place: dock.placeOf(modelData)
            readonly property var tile: dock.tileOf(modelData)
            readonly property var looks: dock.looks.separator

            visible: place.isSeparator
            // A separator is the dock's handle: dragging it resizes the icons; a
            // secondary press opens the dock's menu.
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                // The pointer shows it can be dragged up and down, as over
                // the Dock's divider on a Mac.
                hoverEnabled: true
                cursorShape: Qt.SizeVerCursor

                property real heightAtPress: 0
                property real iconSizeAtPress: 0
                function heightAboveBottom(mouse) {
                    return dock.height - mapToItem(null, mouse.x, mouse.y).y
                }

                onPressed: mouse => {
                    if (mouse.button === Qt.LeftButton) {
                        heightAtPress = heightAboveBottom(mouse)
                        iconSizeAtPress = dock.tileSize - 2 * dock.tileMargin
                    }
                }
                onPositionChanged: mouse => {
                    if (pressedButtons & Qt.LeftButton) {
                        dock.resizeTo(iconSizeAtPress + heightAboveBottom(mouse) - heightAtPress)
                    }
                }
                onReleased: dock.endResize()
                onCanceled: dock.endResize()
                onClicked: mouse => {
                    if (mouse.button === Qt.RightButton) {
                        dock.openMenu(separator.index)
                    }
                }
            }
            height: dock.shelfHeight - looks.bottom - looks.top_gap
            width: tile?.width ?? 0
            x: tile ? Math.floor(tile.x + tile.width / 2 + 0.5) - width / 2 : 0
            y: dock.fromBottom(looks.bottom, height)

            Image {
                anchors.fill: parent
                visible: separator.looks.image !== undefined
                source: visible ? "file://" + dock.themeDirectory + "/" + separator.looks.image : ""
                fillMode: Image.PreserveAspectFit
            }

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: separator.looks.color !== undefined
                width: separator.looks.line_width ?? 1
                height: parent.height
                color: ThemeValues.color(separator.looks.color)
            }
        }
    }

    // Reflections in the shelf, cut off before its front face.
    Item {
        id: reflections
        readonly property var looks: dock.looks.reflection
        visible: looks !== undefined
        clip: true
        x: 0
        width: parent.width
        height: dock.shelfHeight - (looks?.clip_bottom ?? 0)
        y: dock.fromBottom(looks?.clip_bottom ?? 0, height)

        Repeater {
            model: reflections.visible ? placeModel : null
            DockIconEffect {
                drawnWidth: dock.largestIconSize
                required property int index
                required property string modelData
                readonly property var place: dock.placeOf(modelData)
                readonly property var tile: dock.tileOf(modelData)

                visible: !place.isSeparator
                iconSource: tile?.iconSource ?? ""
                stackEntries: tile?.shownStackEntries ?? []
                icons: themeIcons
                previewFrame: dock.previewFrame
                upsideDown: true
                blurRadius: reflections.looks.blur * width
                contrast: reflections.looks.contrast
                brightness: reflections.looks.brightness
                opacity: reflections.looks.opacity * (tile?.shownShare ?? 1)

                x: tile?.iconX ?? 0
                width: tile?.iconSize ?? 0
                // Its top edge starts a little above the icon's lower edge,
                // hidden behind the icon, and it moves down as the icon rises.
                readonly property real topAboveScreenEdge:
                    dock.base + reflections.looks.overlap - (tile?.lift ?? 0)
                y: reflections.height + reflections.looks.clip_bottom - topAboveScreenEdge
            }
        }
    }

    Repeater {
        model: dock.looks.floor_shadow !== undefined ? placeModel : null
        DockIconEffect {
            drawnWidth: dock.largestIconSize
            required property int index
            required property string modelData
            readonly property var place: dock.placeOf(modelData)
            readonly property var tile: dock.tileOf(modelData)
            readonly property real iconSize: tile?.iconSize ?? 0

            visible: !place.isSeparator
            iconSource: tile?.iconSource ?? ""
            stackEntries: tile?.shownStackEntries ?? []
            icons: themeIcons
            previewFrame: dock.previewFrame
            tint: dock.looks.floor_shadow.color
            opacity: tile?.shownShare ?? 1
            blurRadius: dock.looks.floor_shadow.blur * iconSize

            x: tile?.iconX ?? 0
            width: iconSize
            // The documented value where a theme leaves it out.
            heightShare: dock.looks.floor_shadow.height ?? 0.5
            // Centred a quarter of the icon's height above its lower edge.
            y: dock.fromBottom(dock.base + iconSize / 4 - height / 2, height)
        }
    }

    // Lights under running programs; a theme may give a smaller one for small tiles.
    Repeater {
        model: placeModel
        Fill {
            required property int index
            required property string modelData
            readonly property var place: dock.placeOf(modelData)
            readonly property var tile: dock.tileOf(modelData)
            readonly property var looks: dock.looks.indicator
            readonly property bool small: looks.small_fill !== undefined
                                          && dock.tileSize < looks.small_below_tile_size

            visible: !place.isSeparator && (tile?.running ?? false)
            fill: small ? looks.small_fill : looks.fill
            themeDirectory: dock.themeDirectory
            width: small ? looks.small_width : looks.width
            height: looks.height

            x: tile ? Math.trunc(tile.x + tile.width / 2 - width / 2) : 0
            y: dock.fromBottom(Math.trunc(looks.center_height - height / 2), height)
        }
    }

    Repeater {
        id: tiles
        model: placeModel
        onItemAdded: dock.tilesRevision += 1
        onItemRemoved: dock.tilesRevision += 1

        DockTile {
            required property int index
            required property string modelData
            readonly property var place: dock.placeOf(modelData)
            readonly property var resting: dock.row.tiles[index]
            property real restLeft: resting?.left ?? 0
            // Slides only once placed, so a new tile does not slide in from the edge.
            property bool placed: false
            Component.onCompleted: Qt.callLater(() => placed = true)
            Behavior on restLeft {
                enabled: dock.slides && placed
                Slide {}
            }
            readonly property var edges:
                DockLayout.tileEdges(restLeft, resting?.width ?? 0, dock.pushNow)

            entry: place.entry
            appId: place.appId ?? ""
            foreignIconFill: dock.looks.foreign_icon_fill ?? 0.9
            choices: dock.choices
            minimizedWindow: place.window
            custom: place.custom ?? null
            dockFolders: folders
            previewFrame: dock.previewFrame
            readonly property bool showsOpenFolder:
                index === dock.folderIndex && dock.looks.folder?.open_image !== undefined
            folderOpen: showsOpenFolder
            // A minimised window's tile is empty while its picture is being made.
            pictureComing: place.window !== null && dock.showsWindowPictures
                && dock.windowPictureComing(place.window)
            picture: {
                if (place.window !== null && dock.showsWindowPictures) {
                    return dock.windowPicture(place.window, place.entry)
                }
                if (place.isTrash) {
                    return dock.trashPicture
                }
                if (showsOpenFolder) {
                    return "file://" + dock.themeDirectory + "/" + dock.looks.folder.open_image
                }
                if (custom === null) {
                    return ""
                }
                // Not every icon theme has "folder-applications".
                return dock.iconPicture(custom.icon ?? "", folders.isProgramFolder(custom) ? "folder" : undefined)
            }
            opensFolder: custom?.folder !== undefined || folders.isProgramFolder(custom)
            onFolderWanted: dock.showFolder(index)
            onMinimizedWindowWanted: window => dock.bringBack(window)
            // Read once at the largest size while icons change size by the
            // frame (magnified, or resized by hand) and scaled from that:
            // read anew at each size, they kept the shell busy decoding
            // pictures through the whole of a resize.
            drawnIconSize: (dock.magnifies && (dock.magnificationRamp > 0 || dock.magnificationTarget > 0))
                           || dock.draggedIconSize > 0
                ? dock.largestIconSize : 0
            restingIconSize: dock.tileSize - 2 * dock.tileMargin
            maxIconSize: dock.magnifies ? dock.largestIconSize : 0
            name: place.isTrash ? (dock.config.trash_label ?? "")
                // Its own name now, not the one it had when it was put in the Dock.
                : custom?.shell === "app_grid" ? (dock.settings.config.app_grid?.name ?? custom.name)
                : (custom?.name ?? "")
            command: place.isTrash ? (dock.config.trash_command ?? []) : (custom?.command ?? [])
            shellAction: custom?.shell ?? ""
            onShellActionWanted: action => dock.shell?.run(action)
            onMenuWanted: dock.openMenu(index)
            // Not a program in front already; nor the tile of a minimised
            // window, which shows that window, not the program.
            wantsAttention: minimizedWindow === null && !windows.some(window => window.activated)
                            && windows.some(window => attention.asks(window.appId, attention.revision))
            badgeCount: {
                badges.item?.revision
                return minimizedWindow === null && place.entry !== null ? badges.item?.countFor(place.entry.id) ?? 0 : 0
            }
            badgeLooks: dock.looks.badge ?? ({})
            badgeFont: dock.settings.theme.fonts.interface.family
            themeDirectory: dock.themeDirectory
            externallyLaunching: place.entry !== null && dock.launchingEntries[place.entry.id] !== undefined
            onMenuDragged: (windowX, windowY) => placeMenu.markAt(windowX, dock.toScreenY(windowY))
            onMenuReleased: (windowX, windowY) => placeMenu.chooseAt(windowX, dock.toScreenY(windowY))
            onMenuGivenUp: dock.closeMenu()
            draggable: place.listedAs !== undefined
            lifted: dock.dragged !== null && place.listedAs !== undefined
                    && dock.entryText(place.listedAs) === dock.entryText(dock.dragged.listedAs)
            onDragMoved: (windowX, windowY) => dock.dragTo(index, windowX, windowY)
            margin: dock.tileMargin
            bounce: dock.looks.launch_bounce
            pressedDarken: dock.looks.pressed_darken
            // A tile that joins a dock already on screen grows into place.
            appearDuration: dock.settled ? dock.looks.tile_appear_ms : 0
            smallestAppearScale: dock.looks.tile_appear_scale ?? 1

            // Not while a menu is open: its place needs no label.
            pointerOver: (dock.dropOverTrash && place.isTrash)
                         || (dock.menuIndex < 0 && dock.folderIndex < 0 && dock.dragged === null
                             && dock.pointerInside
                             && dock.pointerX >= x && dock.pointerX < x + width)

            // The last tile pointed at keeps the label while it fades out.
            onHoveredChanged: {
                if (hovered) {
                    dock.labelledTile = this
                }
            }

            // Once the pointer rests on it (pointerRests), a tile that runs a
            // shell action lets the shell get ready for it, and a folder
            // shown as a grid or fan gets its window made.
            function getReady() {
                if (shellAction !== "") {
                    dock.shell?.prepare(shellAction)
                }
                if (opensFolder && folders.viewOf(custom) !== "list") {
                    folderOverlay.warmUp()
                }
            }

            x: edges.left
            width: edges.right - edges.left
            height: width
            y: dock.fromBottom(dock.base + lift, height)
        }
    }

    // Programs launched anywhere in the shell (Launchpad, Spotlight, folders,
    // menu bar) bounce on the dock until their first window opens.
    property var launchingEntries: ({})
    function markLaunching(entry) {
        if (!entry || !entry.id) {
            return
        }
        for (const window of ToplevelManager.toplevels.values) {
            if (ApplicationEntry.of(DesktopEntries, window.appId) === entry) {
                return
            }
        }
        const next = Object.assign({}, launchingEntries)
        next[entry.id] = Date.now() + (looks.launch_bounce?.longest_ms ?? 10000)
        launchingEntries = next
    }
    function pruneLaunching() {
        const ids = Object.keys(launchingEntries)
        if (ids.length === 0) {
            return
        }
        const now = Date.now()
        const runningIds = {}
        for (const window of ToplevelManager.toplevels.values) {
            const entry = ApplicationEntry.of(DesktopEntries, window.appId)
            if (entry !== null) {
                runningIds[entry.id] = true
            }
        }
        let changed = false
        const next = {}
        for (const id of ids) {
            if (runningIds[id] || launchingEntries[id] <= now) {
                changed = true
            } else {
                next[id] = launchingEntries[id]
            }
        }
        if (changed) {
            launchingEntries = next
        }
    }
    Timer {
        interval: 500
        repeat: true
        running: Object.keys(dock.launchingEntries).length > 0
        onTriggered: dock.pruneLaunching()
    }
    readonly property var launchListener: function (entry) { dock.markLaunching(entry) }
    Component.onDestruction: StartProgram.offStarted(launchListener)

    // [dock] badges: the numbers programs want on their icons (DockBadge).
    Loader {
        id: badges
        active: dock.choices.value("dock", "badges") ?? true
        sourceComponent: Component {
            LauncherBadges {}
        }
    }

    // Programs whose windows ask for the user's attention bounce (DockTile),
    // until the user turns to them.
    WindowAttention {
        id: attention
    }
    Connections {
        target: ToplevelManager
        function onActiveToplevelChanged() {
            const appId = ToplevelManager.activeToplevel?.appId ?? ""
            if (appId !== "") {
                attention.answered(appId)
            }
        }
    }
    Connections {
        target: ToplevelManager.toplevels
        function onValuesChanged() {
            dock.pruneLaunching()
        }
    }

    // --- The menu of a place ------------------------------------------------------
    // A secondary press opens a menu above the place. Wording is the config's
    // (dock.words), looks the theme's (dock.menu over the ordinary menu).

    property int menuIndex: -1
    property var menuItems: []

    readonly property var words: config.words ?? ({})
    readonly property var menuLooks: Object.assign({}, settings.theme.menu, looks.menu ?? ({}))

    DockMenus {
        id: menus
        config: dock.config
        words: dock.words
        dockFolders: folders
        magnificationWanted: dock.magnificationWanted
        minimizeIntoAppIcon: dock.minimizeIntoAppIcon
        trashIsEmpty: dock.trashIsEmpty
        addableFolders: dock.addableFolders
        resizedByUser: (dock.choices.changed.dock ?? ({})).icon_size !== undefined
    }

    function openMenu(index) {
        showMenu(index, menus.forPlace(places[index], tiles.itemAt(index)))
    }

    function showMenu(index, items) {
        menuItems = items
        heldPointer = pointerInside ? pointerX : -1
        menuIndex = index
    }

    function closeMenu() {
        menuIndex = -1
    }

    function groupsWith(id) {
        const groups = keptGroups.map(group => group.slice())
        if (groups.length === 0) {
            groups.push([])
        }
        groups[0].push(id)
        return groups
    }
    // For the application grid's menu: whether a program is kept in the dock,
    // and keeping or letting it go.
    function keeps(id) {
        if (id === appGridEntry) {
            return keptGroups.some(group => group.some(kept => kept?.shell === "app_grid"))
        }
        return keptGroups.some(group => group.some(kept => entryText(kept) === entryText(id)))
    }
    function setKept(id, kept) {
        if (id === appGridEntry && !kept) {
            choices.set("dock", "groups", keptGroups.map(group => group.filter(place => place?.shell !== "app_grid")))
            return
        }
        choices.set("dock", "groups", kept ? groupsWith(asShellTile(id)) : groupsWithout(id))
    }

    function groupsWithout(listedAs) {
        const wanted = JSON.stringify(listedAs)
        return keptGroups.map(group => group.filter(id => JSON.stringify(id) !== wanted))
    }

    function groupsReplacing(listedAs, replacement) {
        const wanted = JSON.stringify(listedAs)
        return keptGroups.map(group => group.map(id => JSON.stringify(id) === wanted ? replacement : id))
    }

    function menuChosen(id) {
        const place = places[menuIndex]
        const tile = tiles.itemAt(menuIndex)
        closeMenu()

        if (id >= menus.fileBaseId) {
            folders.openEntry(place.custom, listedFiles[id - menus.fileBaseId].path)
        } else if (id === menus.openFolderId) {
            folders.openWhole(place.custom)
        } else if (id >= menus.displayBaseId) {
            const changed = Object.assign({}, place.custom, { display: folders.displays[id - menus.displayBaseId] })
            choices.set("dock", "groups", groupsReplacing(place.listedAs, changed))
        } else if (id >= menus.addFolderBaseId) {
            addFolder(addableFolders[id - menus.addFolderBaseId].place)
        } else if (id >= menus.actionBaseId) {
            tile.runAction(tile.entry.actions[id - menus.actionBaseId])
        } else if (id >= menus.viewBaseId) {
            const changed = Object.assign({}, place.custom, { view: folders.views[id - menus.viewBaseId] })
            choices.set("dock", "groups", groupsReplacing(place.listedAs, changed))
        } else if (id >= menus.orderBaseId) {
            const changed = Object.assign({}, place.custom, { order: folders.orders[id - menus.orderBaseId] })
            choices.set("dock", "groups", groupsReplacing(place.listedAs, changed))
        } else if (id === menus.keepId) {
            choices.set("dock", "groups",
                        place.kept ? groupsWithout(place.listedAs) : groupsWith(place.listedAs))
        } else if (id === menus.removeId) {
            choices.set("dock", "groups", groupsWithout(place.listedAs))
            if (sounds !== null) {
                sounds.play("dock-item-remove")
            }
        } else if (id === menus.openId) {
            tile.activate()
        } else if (id === menus.quitId) {
            // Asks each window to close; the program may still ask about unsaved work.
            for (const window of tile.windows) {
                window.close()
            }
        } else if (id === menus.emptyTrashId) {
            emptyTrash()
        } else if (id === menus.magnificationId) {
            choices.set("dock", "magnification", !magnificationWanted)
        } else if (id === menus.minimizeIntoIconId) {
            choices.set("dock", "minimize_into_app_icon", !minimizeIntoAppIcon)
        } else if (id === menus.originalSizeId) {
            // Left out of the user's file, the size is the desktop's again.
            choices.set("dock", "icon_size", undefined)
        } else if (id === menus.settingsId) {
            Quickshell.execDetached(config.settings_command)
        } else if (id >= menus.windowBaseId) {
            const window = tile.windows[id - menus.windowBaseId]
            if (window !== undefined) {
                if (window.minimized) {
                    dock.bringBack(window)
                } else {
                    window.activate()
                }
            }
        }
    }

    MenuOverlay {
        id: placeMenu
        screen: dock.screen
        settings: dock.settings
        looks: dock.menuLooks
        open: dock.menuIndex >= 0
        items: dock.menuItems

        // Above its place, centred, its pointer ending just above the icon.
        // Its tile is looked up on every opening (tiles are made anew when
        // the dock's places change), and measured while the menu is open; as
        // it fades out after closing, it stays where it was, though the tile
        // may be gone by then (taken out of the dock, say).
        readonly property var openTile: dock.menuIndex >= 0 ? tiles.itemAt(dock.menuIndex) : null
        property real placeMiddle: 0
        property real placeHeight: dock.tileSize
        function measurePlace() {
            if (openTile === null) {
                return
            }
            placeMiddle = openTile.x + openTile.width / 2
            placeHeight = (dock.places[dock.menuIndex]?.isSeparator ?? false) ? dock.tileSize : openTile.width
        }
        onOpenTileChanged: measurePlace()
        Connections {
            target: placeMenu.openTile
            function onXChanged() { placeMenu.measurePlace() }
            function onWidthChanged() { placeMenu.measurePlace() }
        }
        readonly property real iconTopAboveBottom: dock.base + placeHeight - dock.tileMargin
        readonly property real pointerLength: dock.menuLooks.pointer?.height ?? 0

        pointerScreenX: Math.round(placeMiddle)
        menuX: Math.round(placeMiddle - menuWidth / 2)
        readonly property real bottomEdge: screen.height - iconTopAboveBottom - (dock.menuLooks.tile_gap ?? 4)
                                           - pointerLength
        menuY: bottomEdge - menuHeight
        // A long menu, such as a folder's list, scrolls below the panel and
        // opens at its end, next to the dock.
        mostMenuHeight: bottomEdge - (dock.settings.theme.panel?.height ?? 0) - (dock.menuLooks.top_margin ?? 0)
        startsAtEnd: true

        onChosen: id => dock.menuChosen(id)
        onDismissed: dock.closeMenu()
    }

    // --- Folders in the dock ------------------------------------------------------
    // A folder place shows its entries on a press (DockFolders.qml says what
    // they are), as a fan or grid in FolderOverlay or as a list menu; its own
    // menu changes view and order.

    DockFolders {
        id: folders
        config: dock.config
        words: dock.words
        icons: themeIcons
        shell: dock.shell
    }

    // The place whose fan or grid is open, -1 for none.
    property int folderIndex: -1

    // The files a folder's list menu offers, by their place (DockMenus.folderList).
    property var listedFiles: []

    function showFolder(index) {
        const folder = places[index].custom
        folders.listedFolder = folder
        const view = folders.viewOf(folder)
        if (view === "grid" || view === "fan") {
            heldPointer = pointerInside ? pointerX : -1
            folderIndex = index
            return
        }

        const list = menus.folderList(folder, folders.listedEntries, themeIcons)
        listedFiles = list.files
        showMenu(index, list.items)
    }

    function closeFolder() {
        folderIndex = -1
    }

    FolderOverlay {
        id: folderOverlay
        screen: dock.screen
        settings: dock.settings
        plainBoxLooks: dock.menuLooks
        open: dock.folderIndex >= 0
        view: folders.viewOf(folders.listedFolder)
        title: folders.listedFolder?.name ?? ""
        entries: folders.listedEntries
        openLabel: folders.openWholeLabel(folders.listedFolder)
        moreLabel: dock.words.more_in_file_manager ?? "%1 more"
        sharedIcons: themeIcons
        resolveDragPath: file => folders.dragPathOf(folders.listedFolder, file)

        readonly property var tile: dock.folderIndex >= 0 ? tiles.itemAt(dock.folderIndex) : null
        // (The last place is kept while they go away.)
        property real lastAnchorX: 0
        property real lastAnchorY: 0
        onTileChanged: {
            if (tile !== null) {
                lastAnchorX = Math.round(tile.x + tile.width / 2)
                lastAnchorY = screen.height - (dock.base + tile.width - dock.tileMargin)
            }
        }
        anchorX: lastAnchorX
        anchorY: lastAnchorY
        dockThickness: dock.restingHeight

        // Once its window is let go, the folder's entries are too, so that a
        // folder that changes often (Downloads) is not read again and laid
        // out unseen at every change. Not while a folder's list menu shows.
        onVisibleChanged: {
            if (!visible && dock.menuIndex < 0) {
                folders.listedFolder = null
            }
        }

        onFileChosen: path => {
            dock.closeFolder()
            folders.openEntry(folders.listedFolder, path)
        }
        onFolderChosen: {
            dock.closeFolder()
            folders.openWhole(folders.listedFolder)
        }
        onDismissed: dock.closeFolder()
    }

    // The name of the tile under the pointer.
    property var labelledTile: null

    DockLabel {
        visible: dock.looks.label !== undefined && opacity > 0
        looks: dock.looks.label ?? ({})
        font: dock.settings.theme.fonts.dock_label ?? ({})
        text: dock.labelledTile?.labelText ?? ""
        // Not during a resize, when tiles pass under the pointer unpointed.
        wanted: (dock.labelledTile?.hovered ?? false) && dock.draggedIconSize === 0

        x: dock.labelledTile
            ? Math.round(dock.labelledTile.x + dock.labelledTile.width / 2 - width / 2) : 0
        y: dock.labelledTile
            ? dock.labelledTile.y - (dock.looks.label?.gap ?? 0) - height : 0
    }
}
