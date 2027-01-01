// The application grid: every installed application as an icon with its
// name, in pages that cover the whole screen. Typing narrows the icons; a
// touchpad, a drag, the wheel, the arrow keys or the page dots turn pages.
// Looks are the theme's [app_grid], [animation.app_grid] and
// [animation.app_grid_page] (docs/themes/, "Application grid").

import QtQuick
import QtQuick.Effects
import Quickshell
import Quickshell.Wayland
import "AppGridOrder.js" as AppGridOrder
import "ApplicationMatch.js" as ApplicationMatch
import "ApplicationName.js" as ApplicationName
import "StartProgram.js" as StartProgram
import "ThemeValues.js" as ThemeValues

PanelWindow {
    id: grid

    IconSource {
        id: themeIcons
        choices: grid.choices
    }

    // The shell's UserChoices, for the icon the user chose for an
    // application; null if there is none to ask.
    property var choices: null

    function iconFor(entry) {
        return themeIcons.forEntry(entry, "application-x-executable")
    }

    // The settings object written by src/session/make_shell_config.py.
    required property var settings
    property var desktopFill: settings.theme.desktop.background

    readonly property var theme: settings.theme
    readonly property var looks: theme.app_grid ?? ({})
    readonly property var searchLooks: looks.search ?? ({})
    readonly property var dotLooks: looks.page_dots ?? ({})
    readonly property string themeDirectory: settings.theme_directory

    // { kind: "none" | "fade" | "zoom", duration_ms, close_duration_ms }.
    readonly property var motion: (theme.animation ?? ({})).app_grid ?? ({ kind: "none" })
    // With "zoom", the icons come from this size and go back to it: a little
    // larger than at rest. They settle in decelerating and leave
    // accelerating, while the fade beside them keeps an even pace.
    readonly property real awayScale: 1.1
    readonly property int openDuration: motion.kind === "none" ? 0 : (motion.duration_ms ?? 150)
    readonly property int closeDuration: motion.kind === "none" ? 0
                                         : (motion.close_duration_ms ?? openDuration)

    // { kind: "none" | "slide", duration_ms, curve }.
    readonly property var pageMotion: (theme.animation ?? ({})).app_grid_page ?? ({ kind: "none" })

    property bool open: false
    property bool searchEngaged: false

    // The shell's dock, for "Keep in Dock" in a program's menu; may be null.
    property var dock: null

    // An application's icon is being dragged (the dock listens, to take it
    // in). `dragGivenUp` means the grid was closed under the drag.
    signal dragMoved(var entry, string iconSource, real screenX, real screenY)
    signal dragEnded()
    signal dragGivenUp()
    // Whether the drag is over the dock, which then takes the icon.
    readonly property bool overDock: dock !== null && dock.dragged !== null && !dock.draggedOut

    function toggle() {
        if (open) {
            close()
        } else {
            searchField.text = ""
            searchEngaged = false
            openFolderId = ""
            jumpToPage(0)
            open = true
        }
    }

    function close() {
        if (draggedId !== "") {
            letGo()
            dragGivenUp()
        }
        programMenu.open = false
        open = false
    }

    // The window stays until the going-away motion is over, and while the
    // grid is awake, empty and letting the pointer through: made anew, it
    // held the grid's first frame back by 40 to 60 ms (on an Intel laptop).
    readonly property bool showing: open || content.opacity > 0
    visible: awake && keepShown.canShow
    KeepShown {
        id: keepShown
        target: grid
    }
    mask: Region {
        item: grid.showing ? content : null
    }

    // --- Kept light -------------------------------------------------------------
    //
    // A grid of every program holds a picture of each, which adds up to
    // tens of megabytes. So it only builds what it shows (the pages near the
    // one shown, and its blurred backdrop) while it is awake: open, going
    // away, and for a minute after, so that opening it again soon is at
    // once. warmUp() wakes it ahead of time, when the pointer comes to rest
    // on what opens it. Asleep, it holds none of it.
    readonly property bool awake: showing || keptAwake
    // Not the timer's `running`: restarting a running timer stops it first,
    // which put the grid to sleep and woke it again, its window and all, at
    // every pass of the pointer.
    property bool keptAwake: false
    function warmUp() {
        keptAwake = true
        staysAwake.restart()
    }
    Timer {
        id: staysAwake
        interval: 60000
        onTriggered: grid.keptAwake = false
    }

    // Opened asleep (by a key, say), the grid holds its fade-in until its
    // backdrop and the shown page's icons are read, for at most
    // holdLongestMs, rather than fading in empty and filling in after.
    readonly property int holdLongestMs: 150
    property int iconsWaiting: 0
    readonly property bool contentReady: (backdrop.item?.ready ?? false) && iconsWaiting <= 0
    property bool holdingBack: false
    Timer {
        id: holdLimit
        interval: grid.holdLongestMs
        onTriggered: grid.holdingBack = false
    }

    anchors {
        left: true
        right: true
        top: true
        bottom: true
    }
    exclusionMode: ExclusionMode.Ignore
    // Among surfaces of one layer the compositor promises no order, so while
    // the grid is open the dock asks to be above it and the panel hides.
    property var fullScreen: null
    WlrLayershell.layer: fullScreen?.active ? WlrLayer.Overlay : WlrLayer.Top
    // By this name the compositor puts it below the dock there.
    WlrLayershell.namespace: "mavernix-app-grid"
    WlrLayershell.keyboardFocus: open ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None
    color: "transparent"

    // --- What is shown --------------------------------------------------------

    // [app_grid] hidden: programs the user took out of the grid.
    readonly property var hiddenIds: choices?.value("app_grid", "hidden") ?? []
    readonly property var programs: DesktopEntries.applications.values
        .filter(entry => !entry.noDisplay && !hiddenIds.includes(entry.id))
        .sort((first, second) => byName(ApplicationName.of(first, choices), ApplicationName.of(second, choices)))
    function byName(first, second) {
        return first.localeCompare(second)
    }

    // Found by name first, then by what they are or their keywords.
    readonly property string wanted: searchField.text.trim().toLowerCase()
    readonly property var found: wanted === "" ? [] : programs
        .map((entry, place) => ({ id: entry.id, entry: entry, place: place,
                                  strength: ApplicationMatch.strength(entry, wanted, choices) }))
        .filter(one => one.strength > 0)
        .sort((first, second) => second.strength - first.strength || first.place - second.place)

    // The user's own order and folders (AppGridOrder.js), kept in [app_grid]
    // order. With own_order off everything stands by name.
    readonly property bool ownOrder: choices?.value("app_grid", "own_order") ?? true
    readonly property bool hasFolders: folderSlot.item !== null
    readonly property var order: AppGridOrder.complete(choices?.value("app_grid", "order"),
                                                       programs.map(entry => entry.id))
    readonly property var arranged: {
        const entries = {}
        for (const entry of programs) {
            entries[entry.id] = entry
        }
        const items = AppGridOrder.shown(order, entries, hasFolders)
        return ownOrder ? items : items.sort((first, second) => byName(nameOf(first), nameOf(second)))
    }
    function nameOf(item) {
        return item.entries !== undefined ? item.name : ApplicationName.of(item.entry, choices)
    }
    readonly property var items: wanted !== "" ? found : arranged

    function keepOrder(changed) {
        choices?.set("app_grid", "order", changed)
    }
    function takeOut(id) {
        keepOrder(AppGridOrder.takenOut(order, id))
    }
    function moveWithin(id, before) {
        keepOrder(AppGridOrder.movedWithin(order, id, before))
    }
    function renameFolder(id, name) {
        const folder = arranged.find(item => item.id === id)
        if (folder !== undefined && name.trim() !== "" && name.trim() !== folder.name) {
            keepOrder(AppGridOrder.renamed(order, id, name))
        }
    }
    // A new folder is named after what its programs are.
    function folderNameFor(entries) {
        const names = words.folder_names ?? ({})
        for (const entry of entries) {
            const kind = (entry.categories ?? []).find(category => names[category] !== undefined)
            if (kind !== undefined) {
                return names[kind]
            }
        }
        return words.folder_name ?? "Folder"
    }

    function start(entry) {
        StartProgram.start(Quickshell, entry, null)
        close()
    }

    // --- The open folder ------------------------------------------------------

    // The shell's Features; the chosen variant of app_grid_folders shows it.
    required property var features
    property string openFolderId: ""
    readonly property int openFolderIndex:
        openFolderId !== "" && wanted === "" ? items.findIndex(item => item.id === openFolderId) : -1
    readonly property var openFolder: items[openFolderIndex] ?? null
    // Its icon's middle and top, before the grid makes room.
    readonly property point openFolderPlace: Qt.point(cellX(openFolderIndex) + scaledColumnPitch / 2, cellY(openFolderIndex))
    // Holds while the folder shuts, as the variant's room does.
    property int roomRow: 0
    onOpenFolderIndexChanged: {
        if (openFolderIndex >= 0) {
            roomRow = Math.floor((openFolderIndex % perPage) / columns)
        }
    }
    function closeFolder() {
        openFolderId = ""
        takeKeyboard()
    }
    function takeKeyboard() {
        searchField.forceActiveFocus()
    }

    // --- Dragging icons -------------------------------------------------------
    //
    // While something is dragged the others make room for it. That moves them
    // only on the screen: the items change when it is let go, since the cell
    // that holds the press must last until then.

    property string draggedId: ""
    readonly property int draggedFrom: draggedId !== "" ? items.findIndex(item => item.id === draggedId) : -1
    property int landing: -1
    // What it would go into or make a folder with.
    property string gathersWith: ""
    property point dragPlace

    // Where the item at `index` is shown while the others make room.
    function shownIndex(index) {
        if (draggedFrom < 0 || landing < 0) {
            return index
        }
        if (index === draggedFrom) {
            return landing
        }
        if (index > draggedFrom && index <= landing) {
            return index - 1
        }
        return index < draggedFrom && index >= landing ? index + 1 : index
    }

    function drag(id, x, y) {
        if (draggedId === "") {
            draggedId = id
            landing = draggedFrom
        }
        dragPlace = Qt.point(x, y)
        edgeTurn.direction = overDock || wanted !== "" ? 0 : x < 30 ? -1 : x > width - 30 ? 1 : 0

        if (overDock || wanted !== "") {
            settle.stop()
            gathersWith = ""
            landing = draggedFrom
            return
        }
        const column = Math.max(0, Math.min(columns - 1, Math.floor((x - cellX(0)) / scaledColumnPitch)))
        const row = Math.max(0, Math.min(rows - 1, Math.floor((y - scaledGridTop) / scaledRowPitch)))
        const slot = Math.min(items.length - 1, page * perPage + row * columns + column)
        const under = items.find((item, index) => shownIndex(index) === slot)
        const near = Math.hypot(x - cellX(slot) - scaledColumnPitch / 2, y - cellY(slot) - scaledIconSize / 2)
        const isFolder = items[draggedFrom]?.entries !== undefined
        gathersWith = hasFolders && !isFolder && under !== undefined && under.id !== draggedId
            && near < scaledIconSize * 0.45 ? under.id : ""
        // The others move only once the pointer rests, or an icon would run
        // away from what is to be dropped on it.
        if (gathersWith !== "" || !ownOrder || slot === landing) {
            settle.stop()
        } else {
            settle.slot = slot
            settle.restart()
        }
    }
    Timer {
        id: settle
        property int slot: 0
        interval: 180
        onTriggered: grid.landing = slot
    }
    Timer {
        id: edgeTurn
        property int direction: 0
        interval: 700
        repeat: true
        running: grid.draggedId !== "" && direction !== 0
        onTriggered: grid.turnPage(direction)
    }

    function drop() {
        const id = draggedId
        const target = gathersWith
        const others = items.filter(item => item.id !== id)
        const before = others[landing]?.id ?? ""
        const moves = landing !== draggedFrom && ownOrder
        const into = overDock
        letGo()
        if (into || wanted !== "") {
            return
        }
        if (target !== "") {
            const one = programs.find(entry => entry.id === target)
            const other = programs.find(entry => entry.id === id)
            keepOrder(AppGridOrder.gathered(order, id, target, one !== undefined ? folderNameFor([one, other]) : ""))
        } else if (moves) {
            keepOrder(AppGridOrder.moved(order, id, before))
        }
    }
    function letGo() {
        settle.stop()
        edgeTurn.direction = 0
        draggedId = ""
        gathersWith = ""
        landing = -1
    }

    // --- Where things stand -----------------------------------------------------

    readonly property int columns: looks.columns ?? 6
    readonly property int rows: looks.rows ?? 4
    readonly property int perPage: columns * rows
    // Scale the grid proportionally to each screen while keeping it inside
    // the search field above and the page dots below.
    readonly property real baseColumnPitch: looks.column_pitch ?? 160
    readonly property real baseRowPitch: looks.row_pitch ?? 120
    readonly property bool searchFieldShown: grid.choices?.value("app_grid", "search_field") ?? true
    readonly property real searchBottom: (searchLooks.top ?? 24) + (searchLooks.height ?? 28) + 20
    readonly property real dotsReserve: (dotLooks.center_above_bottom ?? 40) + 28
    readonly property real gridScale: {
        if (width <= 0 || height <= 0) {
            return 1
        }
        const fitW = (width * 0.86) / (columns * baseColumnPitch)
        const fitH = Math.max(200, height - searchBottom - dotsReserve) / (rows * baseRowPitch)
        return Math.max(0.6, Math.min(1.55, Math.min(fitW, fitH)))
    }
    readonly property real scaledColumnPitch: Math.round(baseColumnPitch * gridScale)
    readonly property real scaledRowPitch: Math.round(baseRowPitch * gridScale)
    readonly property real scaledIconSize: Math.round((looks.icon_size ?? 64) * gridScale)
    readonly property real scaledGridTop: Math.round(
        searchBottom + Math.max(0, (height - searchBottom - dotsReserve - rows * scaledRowPitch) / 2))
    // The place of the item shown at `index`, on its page. Columns are spread
    // evenly about the page's middle.
    function cellX(index) {
        return Math.round(width / 2 + (Math.max(0, index) % columns - columns / 2) * scaledColumnPitch)
            + Math.round((looks.columns_shift ?? 0) * gridScale)
    }
    function cellY(index) {
        return scaledGridTop + Math.floor(Math.max(0, index) % perPage / columns) * scaledRowPitch
    }
    readonly property int pageCount: Math.max(1, Math.ceil(items.length / perPage))
    onPageCountChanged: jumpToPage(Math.min(page, pageCount - 1))

    // --- Which page is shown --------------------------------------------------

    // Where the strip of pages stands, counted in pages: 0.5 shows half of
    // the first and half of the second.
    property real stripPosition: 0
    readonly property int page: Math.max(0, Math.min(pageCount - 1, Math.round(stripPosition)))

    NumberAnimation {
        id: slide
        target: grid
        property: "stripPosition"
        duration: grid.pageMotion.duration_ms ?? 250
        easing.type: ThemeValues.easing(grid.pageMotion.curve)
    }

    function jumpToPage(number) {
        slide.stop()
        stripPosition = number
    }

    function slideToPage(number) {
        const target = Math.max(0, Math.min(pageCount - 1, number))
        if (pageMotion.kind === "none") {
            jumpToPage(target)
            return
        }
        slide.stop()
        slide.from = stripPosition
        slide.to = target
        slide.start()
    }

    // Counted from where a slide under way is going, so that two quick turns
    // go two pages.
    function turnPage(by) {
        slideToPage((slide.running ? slide.to : page) + by)
    }

    // --- Pulling the strip by hand ---------------------------------------------
    //
    // A pull moves the strip at most one page from its home page. On release
    // it slides on if pulled far enough, and home otherwise.

    property bool pulling: false
    // The page the strip rested on or was sliding to when the pull began. A
    // touchpad's movement often comes in several pulls, and taking the
    // nearest page instead would slide back to a page just left.
    property int pullHomePage: 0
    property real pullStartPosition: 0

    // As a share of the screen's width. The compositor does not report
    // finger speed, so only distance counts.
    readonly property real pullShareThatTurns: 0.12

    function pullBy(pixels) {
        if (!pulling) {
            pullHomePage = slide.running ? slide.to : page
            slide.stop()
            pulling = true
            pullStartPosition = stripPosition
        }
        const wanted = stripPosition - pixels / content.width
        const least = Math.max(0, pullHomePage - 1)
        const most = Math.min(pageCount - 1, pullHomePage + 1)
        stripPosition = Math.max(least, Math.min(most, wanted))
    }

    function endPull() {
        if (!pulling) {
            return
        }
        pulling = false
        const pulled = stripPosition - pullStartPosition
        if (Math.abs(pulled) < pullShareThatTurns) {
            slideToPage(pullHomePage)
            return
        }
        slideToPage(pulled > 0 ? Math.ceil(stripPosition) : Math.floor(stripPosition))
    }

    // A touchpad does not always say when the fingers have left it; a pull
    // without news for this long is taken as over.
    Timer {
        id: pullQuiet
        interval: 150
        onTriggered: grid.endPull()
    }

    function scrolled(wheel) {
        // One notch of a mouse's wheel is 120 units of angle and comes
        // without a beginning or an end.
        const notchUnits = 120
        const angle = Math.abs(wheel.angleDelta.x) > Math.abs(wheel.angleDelta.y)
            ? wheel.angleDelta.x : wheel.angleDelta.y
        const fromWheel = wheel.phase === Qt.NoScrollPhase && Math.abs(angle) >= notchUnits
        const hasDistance = wheel.pixelDelta.x !== 0 || wheel.pixelDelta.y !== 0
        if (fromWheel || !hasDistance) {
            if (angle !== 0) {
                turnPage(angle < 0 ? 1 : -1)
            }
            return
        }

        // A touchpad: the strip follows the fingers along their main direction.
        const distance = Math.abs(wheel.pixelDelta.x) > Math.abs(wheel.pixelDelta.y)
            ? wheel.pixelDelta.x : wheel.pixelDelta.y
        pullBy(distance)
        if (wheel.phase === Qt.ScrollEnd) {
            pullQuiet.stop()
            endPull()
        } else {
            pullQuiet.restart()
        }
    }

    Item {
        id: content
        anchors.fill: parent
        opacity: grid.open && (grid.contentReady || !grid.holdingBack) ? 1 : 0
        Behavior on opacity {
            NumberAnimation { duration: grid.open ? grid.openDuration : grid.closeDuration }
        }

        // The blurred picture is thin at its edges, where a full-screen
        // window would show through; the desktop's own picture does not.
        Loader {
            anchors.fill: parent
            active: grid.awake && (grid.fullScreen?.active ?? false)
            sourceComponent: Fill {
                fill: grid.desktopFill
                themeDirectory: grid.themeDirectory
            }
        }

        Item {
            id: backdropClip
            readonly property bool hasBlur: (grid.looks.background_blur ?? 0) > 0
            readonly property int blurPad: hasBlur ? 96 : 0
            anchors.fill: parent
            clip: true

            Loader {
                id: backdrop
                anchors.fill: parent
                anchors.margins: -backdropClip.blurPad
                active: grid.awake
                sourceComponent: Fill {
                    fill: grid.desktopFill
                    themeDirectory: grid.themeDirectory
                    layer.enabled: backdropClip.hasBlur
                    layer.effect: MultiEffect {
                        readonly property real baseOffset: grid.theme.blur?.offset ?? 1.7
                        readonly property real chosenOffset: grid.choices?.value("blur", "offset") ?? baseOffset
                        readonly property real blurScale: baseOffset > 0 ? chosenOffset / baseOffset : 1.0
                        blurEnabled: backdropClip.hasBlur
                        // The theme gives the blur as a Gaussian's sigma in pixels;
                        // Qt's blurMax is a radius, about three sigmas.
                        blurMax: 64
                        blur: Math.min(1, (3 * (grid.looks.background_blur ?? 0) * blurScale) / 64)
                        autoPaddingEnabled: false
                    }
                }
            }
        }
        Rectangle {
            anchors.fill: parent
            color: ThemeValues.color(grid.looks.background_veil ?? "#00000000")
        }

        // A press on empty space closes; a drag pulls the pages; the wheel
        // and the touchpad turn them.
        MouseArea {
            anchors.fill: parent

            property real lastX: 0
            property real pressedX: 0
            property bool dragging: false
            readonly property real dragStartDistance: 8

            onPressed: mouse => {
                pressedX = mouse.x
                lastX = mouse.x
                dragging = false
            }
            onPositionChanged: mouse => {
                if (!pressed) {
                    return
                }
                if (!dragging && Math.abs(mouse.x - pressedX) < dragStartDistance) {
                    return
                }
                dragging = true
                grid.pullBy(mouse.x - lastX)
                lastX = mouse.x
            }
            onReleased: {
                if (dragging) {
                    grid.endPull()
                } else {
                    grid.close()
                }
            }
            onCanceled: grid.endPull()
            onWheel: wheel => grid.scrolled(wheel)
        }

        // Everything but the backdrop: with "zoom", it settles into place
        // from a little larger as it fades in, as Launchpad's icons do, and
        // grows again as it fades out.
        Item {
            id: foreground
            anchors.fill: parent
            scale: grid.open || grid.motion.kind !== "zoom" ? 1 : grid.awayScale
            Behavior on scale {
                NumberAnimation {
                    duration: grid.open ? grid.openDuration : grid.closeDuration
                    easing.type: grid.open ? Easing.OutQuad : Easing.InQuad
                }
            }

            // --- The icons ----------------------------------------------------

            // Every application has its place on the strip, which is moved so
            // that the shown page is on the screen.
            Item {
                id: strip
                x: -Math.round(grid.stripPosition * content.width)
                width: content.width
                height: content.height

                // A page of icons each, built only while the grid is awake
                // and the page is on screen or next to it, ready for a swipe.
                Repeater {
                    model: grid.pageCount

                    Loader {
                        id: page

                        required property int index
                        readonly property real distance: Math.abs(index - grid.stripPosition)

                        x: index * content.width
                        width: content.width
                        height: content.height
                        // Also the page of an icon being dragged, whose press must
                        // last until it is let go.
                        readonly property bool held:
                            grid.draggedFrom >= 0 && index === Math.floor(grid.draggedFrom / grid.perPage)
                        active: grid.awake && (distance < 2 || held)
                        // The page shown at once; its neighbours a little at a
                        // time, so they do not hold up the first frame.
                        asynchronous: distance >= 0.5
                        visible: distance < 1 || held

                        sourceComponent: Item {
                            Repeater {
                                model: grid.items.slice(page.index * grid.perPage, (page.index + 1) * grid.perPage)

                                AppGridCell {
                                    required property var modelData
                                    required property int index
                                    readonly property int place: page.index * grid.perPage + index
                                    readonly property int shownPlace: grid.shownIndex(place)
                                    readonly property bool belowFolder:
                                        Math.floor(shownPlace % grid.perPage / grid.columns) > grid.roomRow

                                    host: grid
                                    item: modelData
                                    onShownPage: page.distance < 0.5
                                    lifted: grid.draggedId === item.id
                                    takesIn: grid.gathersWith === item.id
                                    opacity: item.id === grid.openFolderId && room.gap > 0 ? 1 : room.fade
                                    x: grid.cellX(shownPlace)
                                       + (Math.floor(shownPlace / grid.perPage) - page.index) * content.width
                                    y: grid.cellY(shownPlace) + restY
                                    readonly property real restY: belowFolder ? room.gap - room.lift : -room.lift
                                    Behavior on x {
                                        enabled: grid.draggedId !== ""
                                        NumberAnimation { duration: 180; easing.type: Easing.OutQuad }
                                    }
                                    Behavior on y {
                                        enabled: grid.draggedId !== ""
                                        NumberAnimation { duration: 180; easing.type: Easing.OutQuad }
                                    }

                                    onChosen: {
                                        if (isFolder) {
                                            grid.openFolderId = item.id
                                        } else {
                                            grid.start(item.entry)
                                        }
                                    }
                                    onMenuWanted: (screenX, screenY) => {
                                        if (!isFolder) {
                                            grid.openMenu(item.entry, screenX, screenY)
                                        }
                                    }
                                    onDraggedTo: (screenX, screenY) => {
                                        if (!isFolder) {
                                            grid.dragMoved(item.entry, iconSource, screenX, screenY)
                                        }
                                        grid.drag(item.id, screenX, screenY)
                                    }
                                    onDropped: {
                                        // drop() may take this cell away.
                                        const ended = !isFolder
                                        const window = grid
                                        window.drop()
                                        if (ended) {
                                            window.dragEnded()
                                        }
                                    }
                                    onDragGivenUp: {
                                        grid.letGo()
                                        grid.dragGivenUp()
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // A folder under the pointer; a program's icon is the dock's to draw.
            Loader {
                active: grid.items[grid.draggedFrom]?.entries !== undefined
                x: grid.dragPlace.x - width / 2
                y: grid.dragPlace.y - grid.scaledIconSize / 2
                z: 1
                sourceComponent: AppGridCell {
                    enabled: false
                    host: grid
                    item: grid.items[grid.draggedFrom]
                }
            }

            // --- The open folder ----------------------------------------------

            FeatureSlot {
                id: folderSlot
                feature: "app_grid_folders"
                features: grid.features
                given: ({ grid: grid, parent: folderPlace })
                onItemChanged: {
                    if (item !== null) {
                        item.parent = folderPlace
                    }
                }
            }
            // The room the variant asks for; none without one.
            QtObject {
                id: room
                readonly property real lift: folderSlot.item?.lift ?? 0
                readonly property real gap: folderSlot.item?.gap ?? 0
                readonly property real fade: folderSlot.item?.fade ?? 1
            }
            Item {
                id: folderPlace
                anchors.fill: parent
                z: 1
            }

            // --- The search field ---------------------------------------------

            // [app_grid] search_field: hidden, it comes with the first letter
            // typed. Only unseen, never invisible: it has the keyboard.
            Item {
                id: searchBox
                opacity: grid.searchFieldShown || searchField.text !== "" ? 1 : 0
                width: grid.searchLooks.width ?? 240
                height: grid.searchLooks.height ?? 28
                x: Math.round((content.width - width) / 2)
                y: grid.searchLooks.top ?? 24

                Fill {
                    anchors.fill: parent
                    fill: grid.searchLooks.background ?? ({ color: "#00000040", radius: 6 })
                    themeDirectory: grid.themeDirectory
                }

                // Centered magnifying glass + "Search" placeholder (hides on click or typing).
                Row {
                    anchors.centerIn: parent
                    spacing: 5
                    visible: !grid.searchEngaged && searchField.text === ""

                    Image {
                        visible: grid.searchLooks.icon !== undefined
                        width: 13
                        height: 13
                        anchors.verticalCenter: parent.verticalCenter
                        fillMode: Image.PreserveAspectFit
                        opacity: 0.72
                        source: grid.searchLooks.icon !== undefined
                            ? "file://" + grid.themeDirectory + "/" + grid.searchLooks.icon : ""
                    }
                    Item {
                        visible: grid.searchLooks.icon === undefined
                        width: 13
                        height: 13
                        anchors.verticalCenter: parent.verticalCenter
                        opacity: 0.72

                        Rectangle {
                            x: 1
                            y: 1
                            width: 8.5
                            height: 8.5
                            radius: width / 2
                            color: "transparent"
                            border.width: 1.5
                            border.color: ThemeValues.color(grid.searchLooks.text_color ?? "#ffffff")
                        }
                        Rectangle {
                            x: 8.2
                            y: 9.2
                            width: 4.5
                            height: 1.5
                            radius: 0.75
                            rotation: 45
                            transformOrigin: Item.Left
                            color: ThemeValues.color(grid.searchLooks.text_color ?? "#ffffff")
                        }
                    }
                    Text {
                        text: qsTr("Search")
                        anchors.verticalCenter: parent.verticalCenter
                        color: ThemeValues.color(grid.searchLooks.text_color ?? "#ffffff")
                        opacity: 0.72
                        font.family: grid.theme.fonts.interface.family
                        font.pixelSize: grid.theme.fonts.interface.size
                    }
                }

                TextInput {
                    id: searchField
                    x: 10
                    width: parent.width - 20
                    anchors.verticalCenter: parent.verticalCenter
                    clip: true
                    focus: true
                    color: ThemeValues.color(grid.searchLooks.text_color ?? "#ffffff")
                    font.family: grid.theme.fonts.interface.family
                    font.pixelSize: grid.theme.fonts.interface.size
                    onTextChanged: {
                        if (text !== "") {
                            grid.searchEngaged = true
                        }
                        grid.openFolderId = ""
                        grid.jumpToPage(0)
                    }

                    // The field has the keyboard for as long as the grid is
                    // up, so the grid's own keys are handled here.
                    Keys.onEscapePressed: {
                        if (text !== "") {
                            text = ""
                            grid.searchEngaged = false
                        } else if (grid.openFolder !== null) {
                            grid.closeFolder()
                        } else if (grid.searchEngaged) {
                            grid.searchEngaged = false
                        } else {
                            grid.close()
                        }
                    }
                    // Return starts the only application left.
                    onAccepted: {
                        if (grid.items.length === 1 && grid.items[0].entry !== undefined) {
                            grid.start(grid.items[0].entry)
                        }
                    }
                    Keys.onPressed: event => {
                        // With text typed, the arrow keys move in the text.
                        if (text !== "" || grid.openFolder !== null) {
                            return
                        }
                        if (event.key === Qt.Key_Left) {
                            grid.turnPage(-1)
                            event.accepted = true
                        } else if (event.key === Qt.Key_Right) {
                            grid.turnPage(1)
                            event.accepted = true
                        }
                    }
                }
                // Keeps a press in the field from closing the grid.
                MouseArea {
                    anchors.fill: parent
                    enabled: searchBox.opacity > 0
                    onClicked: {
                        grid.searchEngaged = true
                        searchField.forceActiveFocus()
                    }
                }
            }

            // --- The page dots --------------------------------------------------

            Row {
                visible: grid.pageCount > 1
                readonly property real dotSize: grid.dotLooks.size ?? 8
                spacing: (grid.dotLooks.pitch ?? 16) - dotSize
                x: Math.round((content.width - width) / 2)
                y: content.height - (grid.dotLooks.center_above_bottom ?? 40) - dotSize / 2

                Repeater {
                    model: grid.pageCount

                    Rectangle {
                        required property int index
                        width: parent.dotSize
                        height: parent.dotSize
                        radius: width / 2
                        color: ThemeValues.color(index === grid.page
                            ? (grid.dotLooks.color ?? "#ffffff")
                            : (grid.dotLooks.other_color ?? "#ffffff50"))

                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -4
                            onClicked: grid.slideToPage(parent.index)
                        }
                    }
                }
            }
        }
    }

    onOpenChanged: {
        if (open) {
            searchField.forceActiveFocus()
            holdingBack = true
            holdLimit.restart()
        } else {
            warmUp()
        }
    }

    // --- A program's menu (secondary click) ---------------------------------

    readonly property var words: (settings.config.app_grid ?? ({}))
    property var menuEntry: null
    readonly property int openId: 1
    readonly property int keepId: 2
    readonly property int hideId: 3

    function openMenu(entry, screenX, screenY) {
        menuEntry = entry
        programMenu.menuX = screenX
        programMenu.menuY = screenY
        const items = [
            { id: openId, label: words.open_label ?? "Open", enabled: true, separator: false,
              checkable: false, checked: false, shortcut: [], children: [] }
        ]
        if (dock !== null) {
            items.push({ id: 0, label: "", enabled: false, separator: true,
                         checkable: false, checked: false, shortcut: [], children: [] })
            items.push({ id: keepId, label: words.keep_in_dock_label ?? "Keep in Dock", enabled: true,
                         separator: false, checkable: true, checked: dock.keeps(entry.id), shortcut: [], children: [] })
        }
        items.push({ id: 0, label: "", enabled: false, separator: true,
                     checkable: false, checked: false, shortcut: [], children: [] })
        items.push({ id: hideId, label: words.hide_label ?? "Hide from the App Grid", enabled: true,
                     separator: false, checkable: false, checked: false, shortcut: [], children: [] })
        programMenu.items = items
        programMenu.open = true
    }

    MenuOverlay {
        id: programMenu
        screen: grid.screen
        settings: grid.settings
        onDismissed: open = false
        onChosen: id => {
            open = false
            const entry = grid.menuEntry
            if (entry === null) {
                return
            }
            if (id === grid.openId) {
                grid.start(entry)
            } else if (id === grid.keepId) {
                grid.dock.setKept(entry.id, !grid.dock.keeps(entry.id))
            } else if (id === grid.hideId) {
                // Setups, Icons shows it again.
                const hidden = grid.choices.value("app_grid", "hidden") ?? []
                grid.choices.set("app_grid", "hidden", hidden.concat([entry.id]))
            }
        }
    }
}
