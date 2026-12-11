// The application grid: every installed application as an icon with its
// name, in pages that cover the whole screen. Typing narrows the icons; a
// touchpad, a drag, the wheel, the arrow keys or the page dots turn pages.
// Looks are the theme's [app_grid], [animation.app_grid] and
// [animation.app_grid_page] (docs/themes/, "Application grid").

import QtQuick
import QtQuick.Effects
import QtQuick.Shapes
import Quickshell
import Quickshell.Wayland
import "ApplicationMatch.js" as ApplicationMatch
import "ApplicationName.js" as ApplicationName
import "StartProgram.js" as StartProgram
import "ThemeValues.js" as ThemeValues

PanelWindow {
    id: grid

    component AppLabel: Item {
        id: caption
        property alias text: label.text
        baselineOffset: label.baselineOffset
        readonly property real shadowStep: Math.max(1, grid.layoutScale * 0.65)
        implicitHeight: label.implicitHeight

        // Stagger the low-opacity edges to soften the shadow with the
        // text renderer's glyph cache, without a separate effect per label.
        Repeater {
            model: [Qt.point(-1, 1), Qt.point(1, 1), Qt.point(0, 2)]

            Text {
                required property point modelData
                x: modelData.x * caption.shadowStep
                y: modelData.y * caption.shadowStep
                width: caption.width
                text: label.text
                font: label.font
                horizontalAlignment: label.horizontalAlignment
                elide: label.elide
                color: "#50000000"
                style: Text.Outline
                styleColor: "#2c000000"
            }
        }

        Text {
            id: label
            width: caption.width
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            color: ThemeValues.color(grid.looks.label_color ?? "#ffffff")
            font.family: grid.theme.fonts.app_grid_label.family
            font.pixelSize: grid.appLabelSize
            font.bold: grid.theme.fonts.app_grid_label.bold ?? false
        }
    }

    component AppIconShadow: Shape {
        id: shadow
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.round(grid.iconSize * 1.34)
        height: width
        y: Math.round((grid.iconSize - height) / 2 + grid.iconSize * 0.12)

        transform: Scale {
            origin.y: shadow.height / 2
            yScale: 0.82
        }

        ShapePath {
            strokeWidth: -1
            fillGradient: RadialGradient {
                centerX: shadow.width / 2
                centerY: shadow.height / 2
                centerRadius: shadow.width / 2
                focalX: centerX
                focalY: centerY
                GradientStop { position: 0; color: "#70000000" }
                GradientStop { position: 0.48; color: "#58000000" }
                GradientStop { position: 0.73; color: "#2c000000" }
                GradientStop { position: 0.9; color: "#0c000000" }
                GradientStop { position: 1; color: "#00000000" }
            }
            PathRectangle {
                x: 0
                y: 0
                width: shadow.width
                height: shadow.height
                radius: shadow.width / 2
            }
        }
    }

    component FolderFrame: Item {
        id: frame
        property bool highlighted: false
        readonly property real rim: Math.max(2, Math.round(width * 0.039))
        readonly property real corner: width * 0.24

        Rectangle {
            x: -1
            y: frame.rim * 0.65
            width: frame.width + 2
            height: frame.height + 1
            radius: frame.corner + 1
            color: "transparent"
            border.width: frame.rim + 1
            border.color: "#32040608"
        }

        Rectangle {
            x: 1
            y: frame.rim * 0.38
            width: frame.width - 2
            height: frame.height
            radius: frame.corner
            color: "transparent"
            border.width: frame.rim
            border.color: "#64040608"
        }

        Rectangle {
            anchors.fill: parent
            radius: frame.corner
            gradient: Gradient {
                GradientStop { position: 0; color: "#52101920" }
                GradientStop { position: 0.55; color: "#24121a21" }
                GradientStop { position: 1; color: "#36161d23" }
            }
        }

        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                strokeWidth: -1
                fillRule: ShapePath.OddEvenFill
                fillGradient: LinearGradient {
                    x1: 0
                    y1: 0
                    x2: 0
                    y2: frame.height
                    GradientStop { position: 0; color: frame.highlighted ? "#eef1f4" : "#d7dadd" }
                    GradientStop { position: 1; color: frame.highlighted ? "#cdd2d7" : "#b3b8bd" }
                }

                PathRectangle { x: 0; y: 0; width: frame.width; height: frame.height; radius: frame.corner }
                PathRectangle {
                    x: frame.rim
                    y: frame.rim
                    width: frame.width - 2 * frame.rim
                    height: frame.height - 2 * frame.rim
                    radius: frame.corner - frame.rim
                }
            }
        }

        Rectangle {
            anchors.fill: parent
            anchors.margins: frame.rim
            radius: frame.corner - frame.rim
            color: "transparent"
            border.width: 1
            border.color: "#a5282c31"
        }

        Rectangle {
            anchors.fill: parent
            anchors.margins: 1
            radius: frame.corner - 1
            color: "transparent"
            border.width: 1
            border.color: "#45ffffff"
        }
    }

    IconSource {
        id: themeIcons
        choices: grid.choices
    }

    // The shell's UserChoices, for the icon the user chose for an
    // application; null if there is none to ask.
    property var choices: null

    function iconFor(entry) {
        const name = themeIcons.nameFor(entry)
        // Qt's ICNS handler can abort in Jasper when an embedded JPEG 2000
        // image is decoded while App Grid loads its icon previews.
        const usable = name.toLowerCase().endsWith(".icns") ? (entry?.icon ?? "") : name
        return themeIcons.path(usable.toLowerCase().endsWith(".icns") ? "" : usable,
                               "application-x-executable")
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

    // The shell's dock, for "Keep in Dock" in a program's menu; may be null.
    property var dock: null
    Connections {
        target: grid.dock

        function onTapped() {
            if (grid.open) {
                grid.close()
            }
        }
    }

    // An application's icon is being dragged (the dock listens, to take it
    // in). `dragGivenUp` means the grid was closed under the drag.
    signal dragMoved(var entry, string iconSource, real screenX, real screenY)
    signal dragEnded()
    signal dragGivenUp()
    property var draggedEntry: null
    property int draggedPage: -1
    property point dragPosition
    property var dropTarget: null
    property string hoveredGroup: ""
    property string armedGroup: ""
    property int edgeDirection: 0
    // Keep the folder delegates alive until the original mouse grab ends.
    property bool draggingOut: false
    property int dragRootPage: 0
    readonly property int rootPageCount: Math.max(1, Math.ceil(rootItems.length / rootPageSize))

    function clearDrag() {
        draggedEntry = null
        draggedPage = -1
        dropTarget = null
        hoveredGroup = ""
        armedGroup = ""
        groupHold.stop()
        edgeDirection = 0
        draggingOut = false
    }

    function updateDrag(point) {
        dragPosition = point
        if (!draggingOut && openedFolder !== null
            && (point.y < folderPanel.y - 8 || point.y > folderPanel.y + folderPanelHeight + 8)) {
            dragRootPage = Math.max(0, Math.floor(rootItems.findIndex(item => item.id === folderId) / rootPageSize))
            draggingOut = true
        }
        const hit = dropAt(point)
        const candidate = hit?.groupCandidate ?? ""
        if (candidate !== hoveredGroup) {
            hoveredGroup = candidate
            armedGroup = ""
            groupHold.stop()
            if (candidate !== "") {
                groupHold.start()
            }
        }
        dropTarget = hit
        const current = draggingOut ? dragRootPage : page
        const count = draggingOut ? rootPageCount : pageCount
        edgeDirection = hit?.group ? 0
            : point.x < 24 && current > 0 ? -1
            : point.x > content.width - 24 && current + 1 < count ? 1 : 0
    }

    Timer {
        id: groupHold
        interval: 450
        onTriggered: {
            const hit = grid.dropAt(grid.dragPosition)
            if (grid.draggedEntry !== null && grid.hoveredGroup !== ""
                && hit?.groupCandidate === grid.hoveredGroup) {
                grid.armedGroup = grid.hoveredGroup
                grid.dropTarget = grid.dropAt(grid.dragPosition)
            }
        }
    }

    Timer {
        interval: 650
        repeat: true
        running: grid.edgeDirection !== 0
        onTriggered: {
            if (grid.draggingOut) {
                grid.dragRootPage += grid.edgeDirection
            } else {
                grid.jumpToPage(grid.page + grid.edgeDirection)
            }
            grid.updateDrag(grid.dragPosition)
        }
    }

    function dropAt(point) {
        if (searchField.text.trim() !== "" || choices === null) {
            return null
        }
        const pitch = draggingOut ? rootCellWidth : cellWidth
        const relativeX = point.x - (draggingOut ? rootColumnX(0) : columnX(0))
        const relativeY = point.y - (draggingOut ? rootGridTop : firstRowTop)
        const shownRows = draggingOut ? gridRows : rows
        const items = draggingOut ? rootItems : applications
        const pageStart = draggingOut ? dragRootPage * rootPageSize : page * perPage
        const row = Math.floor(relativeY / cellHeight)
        if (relativeX < -24 || relativeX > columns * pitch + 24 || row < 0 || row >= shownRows) {
            return null
        }
        const column = Math.max(0, Math.min(columns - 1, Math.floor(relativeX / pitch)))
        const slot = pageStart + row * columns + column
        const index = Math.min(items.length - 1, slot)
        const entry = items[index]
        if (!entry || entry.id === draggedEntry?.id) {
            return null
        }

        const localX = relativeX - (column + 0.5) * pitch
        const localY = relativeY - row * cellHeight
        const folderTarget = isFolder(entry)
        const insideIcon = index === slot && localY >= 0
            && localY <= iconSize + (folderTarget ? 8 : 0)
            && Math.abs(localX) <= iconSize * (folderTarget ? 0.56 : 0.32)
        const acceptsApp = insideIcon && !isFolder(draggedEntry)
        const existingFolder = acceptsApp && folderTarget
            && (openedFolder === null || (draggingOut && entry.id !== folderId))
        const groupCandidate = acceptsApp && !folderTarget && openedFolder === null ? itemKey(entry) : ""
        return { index: index, groupCandidate: groupCandidate,
            group: existingFolder || (groupCandidate !== "" && groupCandidate === armedGroup),
            after: localX >= 0 || index < slot }
    }

    readonly property int reorderSource: draggedEntry === null || draggingOut
        ? -1 : applications.findIndex(item => item.id === draggedEntry.id)
    readonly property int reorderDestination: {
        if (reorderSource < 0 || dropTarget === null || dropTarget.group) {
            return -1
        }
        // An insertion before removing the source has one extra slot.
        const insertion = dropTarget.index + (dropTarget.after ? 1 : 0)
        return insertion > reorderSource ? insertion - 1 : insertion
    }

    function previewSlot(index) {
        if (reorderDestination < 0) {
            return index
        }
        if (reorderSource < index && index <= reorderDestination) {
            return index - 1
        }
        if (reorderDestination <= index && index < reorderSource) {
            return index + 1
        }
        return index
    }

    function releaseDrag(point) {
        const entry = draggedEntry
        const drop = dropAt(point)
        const target = drop ? (draggingOut ? rootItems : applications)[drop.index] : null
        const fromFolder = draggingOut && target !== null
        const destinationPage = dragRootPage
        clearDrag()
        if (target !== null) {
            dragGivenUp()
            if (fromFolder) {
                // Capture the anchor before removing membership. The folder itself
                // can disappear if the dragged app was its last member.
                const remaining = foldersWithoutMember(entry.id, folderName.text.trim())
                if (drop.group) {
                    choices.set("app_grid", "folders", foldersWithMember(remaining, target.id, entry.id))
                } else {
                    const order = reorderedRoot(entry, target, drop.after)
                    choices.setValues("app_grid", { order: order, folders: remaining })
                }
                folderParentPage = destinationPage
                finishCloseFolder()
            } else if (drop.group) {
                putInFolder(entry, target)
            } else {
                reorder(entry, target, drop.after)
            }
        } else if (!isFolder(entry)) {
            dragEnded()
        }
    }

    function moveId(order, id, anchor, after) {
        const remaining = order.filter(current => current !== id)
        const position = remaining.indexOf(anchor)
        remaining.splice(position + (after ? 1 : 0), 0, id)
        return remaining
    }

    function reorder(entry, target, after) {
        if (openedFolder !== null) {
            const members = moveId(openedFolder.members, entry.id, target.id, after)
            choices.set("app_grid", "folders", folders.map(folder => folder.id === folderId
                ? Object.assign({}, folder, { members: members }) : folder))
        } else {
            choices.set("app_grid", "order", reorderedRoot(entry, target, after))
        }
    }

    function reorderedRoot(entry, target, after) {
        // Keep the positions of hidden or temporarily uninstalled apps.
        const order = rootOrder.slice()
        for (const item of rootItems) {
            const key = itemKey(item)
            if (order.includes(key)) {
                continue
            }
            const anchor = isFolder(item) ? order.indexOf("app:" + item.members[0]) : -1
            order.splice(anchor < 0 ? order.length : anchor, 0, key)
        }
        return moveId(order, itemKey(entry), itemKey(target), after)
    }

    function toggle() {
        if (open) {
            close()
        } else {
            searchField.text = ""
            jumpToPage(0)
            open = true
        }
    }

    function close() {
        if (draggedEntry !== null) {
            clearDrag()
            dragGivenUp()
        }
        closeFolder(true)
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
    WlrLayershell.layer: WlrLayer.Top
    WlrLayershell.keyboardFocus: open ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None
    color: "transparent"

    // --- What is shown --------------------------------------------------------

    readonly property var installedApplications: {
        const wanted = searchField.text.trim().toLowerCase()
        const list = []
        // [app_grid] hidden: programs the user took out of the grid.
        const hidden = grid.choices?.value("app_grid", "hidden") ?? []
        for (const entry of DesktopEntries.applications.values) {
            if (entry.noDisplay || hidden.includes(entry.id)) {
                continue
            }
            let strength = 0
            if (wanted !== "") {
                strength = ApplicationMatch.strength(entry, wanted, grid.choices)
                if (strength === 0) {
                    continue
                }
            }
            list.push({ entry: entry, strength: strength })
        }
        // Found by name first, then by what they are or their keywords.
        list.sort((first, second) => second.strength - first.strength
                                     || ApplicationName.of(first.entry, grid.choices)
                                            .localeCompare(ApplicationName.of(second.entry, grid.choices)))
        return list.map(found => found.entry)
    }

    // Folders store desktop-entry IDs so they survive renames and reinstallation.
    readonly property var folders: choices?.value("app_grid", "folders") ?? []
    property string folderId: ""
    property int folderParentPage: 0
    readonly property var openedFolder: folders.find(folder => folder.id === folderId) ?? null
    readonly property var rootOrder: choices?.value("app_grid", "order") ?? []
    readonly property var applications: openedFolder !== null ? entriesIn(openedFolder)
        : searchField.text.trim() !== "" ? installedApplications : rootItems
    readonly property var rootItems: {
        const folderFor = new Map()
        const folderAt = new Map()
        for (const folder of folders) {
            const members = entriesIn(folder)
            if (members.length === 0) {
                continue
            }
            folderAt.set(members[0].id, folder)
            for (const member of members) {
                folderFor.set(member.id, folder)
            }
        }
        const items = []
        for (const entry of installedApplications) {
            if (folderAt.has(entry.id)) {
                items.push(folderAt.get(entry.id))
            } else if (!folderFor.has(entry.id)) {
                items.push(entry)
            }
        }
        if (rootOrder.length === 0) {
            return items
        }
        const ranks = new Map(rootOrder.map((id, index) => [id, index]))
        function rank(item) {
            return ranks.get(itemKey(item))
                ?? (isFolder(item) ? ranks.get("app:" + item.members[0]) : undefined)
                ?? rootOrder.length
        }
        return items.sort((first, second) => rank(first) - rank(second))
    }

    function itemKey(item) {
        return (isFolder(item) ? "folder:" : "app:") + item.id
    }

    function isFolder(item) {
        return item?.members !== undefined
    }

    function nameFor(item) {
        return isFolder(item) ? item.name : ApplicationName.of(item, choices)
    }

    function entriesIn(folder) {
        return folder.members.map(id => installedApplications.find(entry => entry.id === id)).filter(Boolean)
    }

    function showFolder(folder, rename) {
        folderParentPage = page
        searchField.text = ""
        folderId = folder.id
        jumpToPage(0)
        folderName.text = folder.name
        folderName.forceActiveFocus()
        if (rename) {
            folderName.selectAll()
        }
    }

    property bool folderClosing: false
    property bool handingOffFolder: false
    property int handoffFrames: 0

    // Keep drawing the returning row icons while the regular grid delegates
    // are rebuilt. Swap only after the new page has had a chance to render.
    FrameAnimation {
        running: grid.handingOffFolder
        onTriggered: {
            grid.handoffFrames += 1
            const pageItem = pages.itemAt(grid.page)?.item
            if (grid.handoffFrames >= 2 && ((pageItem?.picturesReady() ?? false) || elapsedTime >= 0.18)) {
                grid.handingOffFolder = false
            }
        }
    }

    function closeFolder(immediate) {
        if (folderId === "" || (folderClosing && !immediate)) {
            return
        }
        if (open) {
            saveFolderName()
        }
        if (immediate || openedFolder === null || motion.kind === "none" || folderReveal <= 0) {
            finishCloseFolder()
        } else {
            folderClosing = true
        }
    }

    function finishCloseFolder() {
        if (folderClosing && folderReveal <= 0 && open) {
            handoffFrames = 0
            handingOffFolder = true
        }
        folderId = ""
        folderClosing = false
        jumpToPage(Math.min(folderParentPage, pageCount - 1))
        searchField.forceActiveFocus()
    }

    function saveFolderName() {
        const name = folderName.text.trim()
        if (openedFolder === null) {
            return
        }
        if (name !== "" && name !== openedFolder.name) {
            choices.set("app_grid", "folders", folders.map(folder => folder.id === folderId
                ? Object.assign({}, folder, { name: name }) : folder))
        }
        folderName.text = openedFolder.name
    }

    function foldersWithMember(items, folderId, entryId) {
        return items.map(folder => folder.id === folderId
            ? Object.assign({}, folder, { members: folder.members.concat(entryId) }) : folder)
    }

    function putInFolder(entry, target) {
        if (isFolder(target)) {
            choices.set("app_grid", "folders", foldersWithMember(folders, target.id, entry.id))
            return
        }
        const folder = {
            id: "folder-" + Date.now(),
            name: words.new_folder_label ?? "New Folder",
            members: [target.id, entry.id]
        }
        choices.set("app_grid", "folders", folders.concat(folder))
        showFolder(folder, true)
    }

    function foldersWithoutMember(id, name) {
        const folder = openedFolder
        const members = folder.members.filter(member => member !== id)
        if (members.length === 0) {
            return folders.filter(candidate => candidate.id !== folder.id)
        }
        return folders.map(candidate => candidate.id === folder.id
            ? Object.assign({}, candidate, { members: members, name: name || candidate.name }) : candidate)
    }

    function removeFromFolder(id) {
        if (openedFolder === null) {
            return
        }
        choices.set("app_grid", "folders", foldersWithoutMember(id, folderName.text.trim()))
        if (openedFolder === null) {
            closeFolder()
        }
    }

    readonly property int gridColumns: Math.max(1, looks.columns ?? 6)
    readonly property int gridRows: Math.max(1, looks.rows ?? 4)
    readonly property int columns: gridColumns
    readonly property int rows: openedFolder === null ? gridRows : Math.min(gridRows, 4)
    readonly property int visibleRows: openedFolder === null ? rows
        : Math.max(1, Math.min(rows, Math.ceil((applications.length - page * perPage) / columns)))
    readonly property real headerScale: Math.min(1.8, Math.max(1, content.height / 1080))
    readonly property int appLabelSize: Math.max(10, Math.round(theme.fonts.app_grid_label.size * layoutScale * 0.82))
    readonly property int searchTextSize: Math.max(10, Math.round(theme.fonts.interface.size * headerScale * 0.94))
    readonly property real availableTop: searchBox.y + searchBox.height + 18
    readonly property real availableBottom: content.height - (dotLooks.center_above_bottom ?? 40) - 16
    readonly property real baseColumn: looks.column_pitch ?? 160
    readonly property real baseRow: looks.row_pitch ?? 120
    readonly property real layoutScale: Math.max(0.35, Math.min(
        Math.max(1, content.height / 864),
        (content.width - 32) / (gridColumns * baseColumn),
        (availableBottom - availableTop) / (gridRows * baseRow)))
    readonly property real cellWidth: rootCellWidth
    readonly property real cellHeight: baseRow * layoutScale
    readonly property real iconSize: Math.round((looks.icon_size ?? 64) * layoutScale)
    readonly property real labelBaseline:
        Math.round((looks.label_baseline ?? ((looks.icon_size ?? 64) + 18)) * layoutScale)
    readonly property real rootCellWidth: baseColumn * layoutScale
    readonly property int rootPageSize: gridColumns * gridRows
    readonly property real rootGridTop: Math.max(availableTop,
        Math.round((availableTop + availableBottom - gridRows * cellHeight) / 2))
    readonly property int folderSlot: Math.max(0, rootItems.findIndex(item => item.id === folderId)) % rootPageSize
    readonly property int folderRow: Math.floor(folderSlot / gridColumns)
    readonly property real folderAnchorX: rootColumnX(folderSlot % gridColumns) + rootCellWidth / 2
    readonly property real folderIconBottom: rootGridTop + folderRow * cellHeight + labelBaseline
    readonly property real folderHeaderHeight: Math.round(49 * headerScale)
    readonly property real folderPanelHeight:
        folderHeaderHeight + (visibleRows - 1) * cellHeight + labelBaseline + 24
    readonly property real folderPanelTop: Math.min(folderIconBottom + 6, availableBottom - folderPanelHeight)
    readonly property real folderPanelWidth: content.width
    readonly property var parentPage: {
        if (handingOffFolder) {
            const start = Math.min(folderParentPage, rootPageCount - 1) * rootPageSize
            return rootItems.slice(start, start + rootPageSize)
        }
        if (openedFolder === null) {
            return []
        }
        const index = rootItems.findIndex(item => item.id === folderId)
        const start = draggingOut ? dragRootPage * rootPageSize
            : Math.max(0, Math.floor(index / rootPageSize) * rootPageSize)
        return rootItems.slice(start, start + rootPageSize)
    }
    readonly property real firstRowTop: openedFolder === null ? rootGridTop : folderPanelTop + folderHeaderHeight
    property real folderReveal: openedFolder === null || folderClosing || draggingOut ? 0 : 1
    onFolderRevealChanged: {
        if (folderClosing && folderReveal <= 0) {
            Qt.callLater(() => {
                if (folderClosing && folderReveal <= 0) {
                    finishCloseFolder()
                }
            })
        }
    }
    Behavior on folderReveal {
        enabled: grid.motion.kind !== "none"
        NumberAnimation {
            duration: 200
            easing.type: grid.folderClosing ? Easing.InOutCubic : Easing.OutCubic
        }
    }

    function rootColumnX(column) {
        return Math.round((content.width - gridColumns * rootCellWidth) / 2 + column * rootCellWidth)
            + (looks.columns_shift ?? 0)
    }

    function columnX(column) {
        return Math.round((content.width - columns * cellWidth) / 2 + column * cellWidth)
            + (looks.columns_shift ?? 0)
    }
    readonly property int perPage: columns * rows
    readonly property int pageCount: Math.max(1, Math.ceil(applications.length / perPage))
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

        Loader {
            id: backdrop
            anchors.fill: parent
            active: grid.awake
            sourceComponent: Fill {
                fill: grid.desktopFill
                themeDirectory: grid.themeDirectory
                layer.enabled: true
                layer.effect: MultiEffect {
                    blurEnabled: (grid.looks.background_blur ?? 0) > 0
                    blur: 1
                    // The theme gives the blur as a Gaussian's sigma in pixels;
                    // Qt's blurMax is a radius, about three sigmas.
                    blurMax: 3 * (grid.looks.background_blur ?? 0)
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
                } else if (grid.openedFolder !== null) {
                    grid.closeFolder()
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

            Item {
                visible: grid.openedFolder !== null || grid.handingOffFolder
                anchors.fill: parent
                clip: true

                Repeater {
                    model: grid.parentPage

                    Item {
                        required property var modelData
                        required property int index
                        readonly property bool selected: modelData.id === grid.folderId
                        readonly property bool folderTile: grid.isFolder(modelData)
                        readonly property int row: Math.floor(index / grid.gridColumns)
                        readonly property real baseY: grid.rootGridTop + row * grid.cellHeight
                        readonly property real shift: row <= grid.folderRow
                            ? grid.folderPanelTop - grid.folderIconBottom - 16
                            : Math.max(12, grid.folderPanelTop + grid.folderPanelHeight + 12
                                    - (grid.rootGridTop + (grid.folderRow + 1) * grid.cellHeight))
                        width: grid.rootCellWidth
                        height: grid.iconSize
                        x: grid.rootColumnX(index % grid.gridColumns)
                        y: baseY + shift * grid.folderReveal
                        opacity: selected ? 1 : 1 - 0.76 * grid.folderReveal

                        Rectangle {
                            readonly property var landing: grid.draggingOut ? grid.dropTarget : null
                            visible: !(landing?.group ?? false)
                                && landing?.index === grid.dragRootPage * grid.rootPageSize + index
                            x: landing?.after ? parent.width - 4 : 0
                            width: 4
                            height: grid.labelBaseline
                            radius: 2
                            color: "#b9e8ff"
                        }

                        FolderFrame {
                            anchors.centerIn: parent
                            width: grid.iconSize + 8
                            height: width
                            highlighted: (selected && grid.folderReveal > 0)
                                || (grid.draggingOut && grid.dropTarget?.group
                                    && grid.dropTarget.index === grid.dragRootPage * grid.rootPageSize + index)
                            visible: folderTile
                        }

                        AppIconShadow {
                            visible: !folderTile && parentPicture.status === Image.Ready
                        }

                        Image {
                            id: parentPicture
                            anchors.centerIn: parent
                            width: grid.iconSize
                            height: width
                            visible: !folderTile
                            source: folderTile ? "" : grid.iconFor(modelData)
                            sourceSize: Qt.size(width * Screen.devicePixelRatio, height * Screen.devicePixelRatio)
                        }

                        Grid {
                            anchors.horizontalCenter: parent.horizontalCenter
                            y: Math.round(grid.iconSize * 0.1)
                            visible: folderTile
                            columns: 3
                            spacing: Math.round(grid.iconSize * 0.045)

                            Repeater {
                                model: folderTile ? grid.entriesIn(modelData).slice(0, 9) : []

                                Image {
                                    required property var modelData
                                    width: Math.round(grid.iconSize * 0.24)
                                    height: width
                                    sourceSize: Qt.size(width * Screen.devicePixelRatio,
                                                        height * Screen.devicePixelRatio)
                                    source: grid.iconFor(modelData)
                                }
                            }
                        }

                        AppLabel {
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: parent.width - 8
                            y: grid.labelBaseline - baselineOffset
                            text: grid.nameFor(modelData)
                        }

                        MouseArea {
                            anchors.fill: parent
                            enabled: selected
                            onClicked: grid.closeFolder()
                        }
                    }
                }
            }

            Item {
                id: folderPanel
                visible: grid.openedFolder !== null
                anchors.horizontalCenter: parent.horizontalCenter
                y: grid.folderPanelTop
                width: grid.folderPanelWidth
                height: grid.folderPanelHeight * grid.folderReveal
                readonly property color edgeTone: "#ae181717"
                readonly property real edgeFade: Math.min(0.45,
                    Math.round(12 * grid.headerScale) / Math.max(1, height))
                Canvas {
                    id: panelShade
                    visible: folderPanel.visible && folderPanel.height > 0
                    // The tint only contains gradients. A smaller texture is
                    // enough and avoids reallocating a full-width image every frame.
                    width: Math.max(1, Math.ceil(folderPanel.width / 4))
                    height: Math.max(1, Math.ceil(folderPanel.height / 4))
                    transform: Scale {
                        xScale: folderPanel.width / panelShade.width
                        yScale: folderPanel.height / panelShade.height
                    }
                    readonly property real sideFade: Math.min(0.14,
                        150 * grid.headerScale / Math.max(1, folderPanel.width))
                    onWidthChanged: requestPaint()
                    onHeightChanged: requestPaint()
                    onSideFadeChanged: requestPaint()
                    onVisibleChanged: if (visible) requestPaint()
                    Connections {
                        target: folderPanel
                        function onEdgeFadeChanged() { panelShade.requestPaint() }
                    }

                    onPaint: {
                        const ctx = getContext("2d")
                        ctx.reset()
                        ctx.clearRect(0, 0, width, height)
                        const edge = folderPanel.edgeFade
                        const shade = ctx.createLinearGradient(0, 0, 0, height)
                        const colors = ["rgba(24,23,23,0.68)", "rgba(25,24,24,0.63)",
                            "rgba(28,27,26,0.51)", "rgba(31,29,27,0.39)", "rgba(32,30,28,0.34)"]
                        for (let i = 0; i < colors.length; ++i) {
                            const position = edge * i / (colors.length - 1)
                            shade.addColorStop(position, colors[i])
                            shade.addColorStop(1 - position, colors[i])
                        }
                        ctx.fillStyle = shade
                        ctx.fillRect(0, 0, width, height)

                        const sides = ctx.createLinearGradient(0, 0, width, 0)
                        sides.addColorStop(0, "transparent")
                        sides.addColorStop(sideFade * 0.5, "rgba(255,255,255,0.45)")
                        sides.addColorStop(sideFade, "white")
                        sides.addColorStop(1 - sideFade, "white")
                        sides.addColorStop(1 - sideFade * 0.5, "rgba(255,255,255,0.45)")
                        sides.addColorStop(1, "transparent")
                        ctx.globalCompositeOperation = "destination-in"
                        ctx.fillStyle = sides
                        ctx.fillRect(0, 0, width, height)
                    }
                }

                Rectangle {
                    width: Math.max(0, pointer.x)
                    height: 1
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: "transparent" }
                        GradientStop { position: Math.min(1, panelShade.sideFade * folderPanel.width / Math.max(1, pointer.x)); color: "#42ffffff" }
                    }
                }

                Rectangle {
                    x: pointer.x + pointer.width
                    width: Math.max(0, parent.width - x)
                    height: 1
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: Math.max(0, 1 - panelShade.sideFade * folderPanel.width / Math.max(1, folderPanel.width - pointer.x - pointer.width)); color: "#42ffffff" }
                        GradientStop { position: 1; color: "transparent" }
                    }
                }

                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: 1
                    opacity: grid.folderReveal
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: "transparent" }
                        GradientStop { position: panelShade.sideFade; color: "#3dffffff" }
                        GradientStop { position: 1 - panelShade.sideFade; color: "#3dffffff" }
                        GradientStop { position: 1; color: "transparent" }
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    onWheel: wheel => grid.scrolled(wheel)
                }

                Shape {
                    id: pointer
                    x: Math.round(grid.folderAnchorX - width / 2)
                    y: -height
                    width: Math.round(30 * grid.headerScale)
                    height: Math.round(12 * grid.headerScale)
                    opacity: grid.folderReveal

                    ShapePath {
                        fillColor: folderPanel.edgeTone
                        strokeColor: "#42ffffff"
                        strokeWidth: 1
                        startX: 0
                        startY: pointer.height
                        PathLine { x: pointer.width / 2; y: 1 }
                        PathLine { x: pointer.width; y: pointer.height }
                    }
                }
            }

            // --- The icons ----------------------------------------------------

            // Every application has its place on the strip, which is moved so
            // that the shown page is on the screen.
            Item {
                id: strip
                enabled: !grid.folderClosing
                opacity: grid.handingOffFolder ? 0
                    : grid.openedFolder === null ? 1 : Math.max(0, (grid.folderReveal - 0.3) / 0.7)
                x: -Math.round(grid.stripPosition * content.width)
                width: content.width
                height: content.height

                // A page of icons each, built only while the grid is awake
                // and the page is on screen or next to it, ready for a swipe.
                Repeater {
                    id: pages
                    model: grid.pageCount

                    Loader {
                        id: page

                        required property int index
                        readonly property real distance: Math.abs(index - grid.stripPosition)

                        x: index * content.width
                        width: content.width
                        height: content.height
                        // Also the page of an icon being dragged out, whose press
                        // must last until it is let go.
                        active: grid.awake && (distance < 2 || index === grid.draggedPage)
                        // The page shown at once; its neighbours a little at a
                        // time, so they do not hold up the first frame.
                        asynchronous: distance >= 0.5
                        visible: distance < 1 || index === grid.draggedPage
                            || (grid.reorderDestination >= 0 && distance < 2)

                        sourceComponent: Item {
                            function picturesReady() {
                                for (let index = 0; index < cells.count; ++index) {
                                    if (!(cells.itemAt(index)?.pictureReady() ?? false)) {
                                        return false
                                    }
                                }
                                return true
                            }

                            Repeater {
                                id: cells
                                model: grid.applications.slice(page.index * grid.perPage,
                                                               (page.index + 1) * grid.perPage)

                                Item {
                                    id: cell

                                    required property var modelData
                                    required property int index

                                    readonly property int column: index % grid.columns
                                    readonly property int row: Math.floor(index / grid.columns)
                                    readonly property int slot: page.index * grid.perPage + index
                                    readonly property int visualSlot: grid.previewSlot(slot)
                                    readonly property int visualPage: Math.floor(visualSlot / grid.perPage)
                                    readonly property int visualRow:
                                        Math.floor((visualSlot % grid.perPage) / grid.columns)
                                    readonly property bool folder: grid.isFolder(modelData)
                                    readonly property var drop:
                                        grid.dropTarget?.index === page.index * grid.perPage + index
                                            ? grid.dropTarget : null
                                    readonly property bool dropTarget: drop?.group ?? false

                                    function pictureReady() {
                                        if (!folder) {
                                            return icon.status !== Image.Loading
                                        }
                                        for (let index = 0; index < thumbnails.count; ++index) {
                                            const thumbnail = thumbnails.itemAt(index)
                                            if (!thumbnail || thumbnail.status === Image.Loading) {
                                                return false
                                            }
                                        }
                                        return true
                                    }

                                    width: grid.cellWidth
                                    height: grid.cellHeight
                                    x: grid.columnX(column)
                                    y: grid.firstRowTop + row * height
                                    opacity: press.dragging ? 0 : 1

                                    Translate {
                                        id: slideOffset
                                        x: grid.columnX(cell.visualSlot % grid.columns) - cell.x
                                            + (cell.visualPage - page.index) * content.width
                                        y: (cell.visualRow - cell.row) * cell.height

                                        Behavior on x {
                                            enabled: grid.motion.kind !== "none"
                                            NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
                                        }
                                        Behavior on y {
                                            enabled: grid.motion.kind !== "none"
                                            NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
                                        }
                                    }
                                    transform: slideOffset

                                    FolderFrame {
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        y: -4
                                        width: grid.iconSize + 8
                                        height: width
                                        highlighted: cell.dropTarget
                                        visible: cell.folder
                                    }

                                    Rectangle {
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        y: -4
                                        width: grid.iconSize + 8
                                        height: width
                                        radius: Math.round(width / 7)
                                        color: cell.dropTarget ? "#5090c8b0" : "#bc233847"
                                        border.width: Math.max(1, Math.round(grid.iconSize * 0.045))
                                        border.color: cell.dropTarget ? "#e5f4ff" : "#a8b8c5cc"
                                        visible: !cell.folder && cell.dropTarget
                                    }


                                    Grid {
                                        id: preview
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        y: Math.round(grid.iconSize * 0.1)
                                        columns: 3
                                        spacing: Math.round(grid.iconSize * 0.045)
                                        visible: cell.folder

                                        Repeater {
                                            id: thumbnails
                                            model: cell.folder ? grid.entriesIn(cell.modelData).slice(0, 9) : []

                                            Image {
                                                required property var modelData
                                                width: Math.round(grid.iconSize * 0.24)
                                                height: width
                                                source: grid.iconFor(modelData)
                                                sourceSize: Qt.size(width * Screen.devicePixelRatio,
                                                                    height * Screen.devicePixelRatio)
                                                asynchronous: !source.toString().startsWith("image://icon/")
                                            }
                                        }
                                    }

                                    AppIconShadow {
                                        visible: !cell.folder && icon.status === Image.Ready
                                    }

                                    Image {
                                        id: icon
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        width: grid.iconSize
                                        height: grid.iconSize
                                        visible: !cell.folder
                                        sourceSize: Qt.size(width * Screen.devicePixelRatio,
                                                            height * Screen.devicePixelRatio)
                                        // Off the main thread: there is one for every program.
                                        // (Not Quickshell's stand-ins; see FolderGridCell.)
                                        asynchronous: !source.toString().startsWith("image://icon/")
                                        source: cell.folder ? "" : grid.iconFor(cell.modelData)
                                        opacity: press.pressed ? 0.6 : 1

                                        // Counted in grid.iconsWaiting while on the page shown.
                                        readonly property bool waiting: page.distance < 0.5 && status === Image.Loading
                                        onWaitingChanged: grid.iconsWaiting += waiting ? 1 : -1
                                        Component.onCompleted: {
                                            if (waiting) {
                                                grid.iconsWaiting += 1
                                            }
                                        }
                                        Component.onDestruction: {
                                            if (waiting) {
                                                grid.iconsWaiting -= 1
                                            }
                                        }
                                    }

                                    AppLabel {
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        width: parent.width - 8
                                        y: grid.labelBaseline - baselineOffset
                                        text: grid.nameFor(cell.modelData)
                                    }

                                    MouseArea {
                                        id: press
                                        // The icon and its name, not the whole cell: between
                                        // icons a press means "close".
                                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        width: grid.iconSize + 24
                                        height: grid.labelBaseline + 6

                                        readonly property real dragStartDistance: 8
                                        property real pressedX: 0
                                        property real pressedY: 0
                                        readonly property bool dragging: grid.draggedEntry?.id === cell.modelData.id
                                        // The press that ended a drag is not a click.
                                        property bool wasDragged: false

                                        onPressed: mouse => {
                                            pressedX = mouse.x
                                            pressedY = mouse.y
                                            wasDragged = false
                                            if (mouse.button === Qt.RightButton) {
                                                const point = mapToItem(null, mouse.x, mouse.y)
                                                grid.openMenu(cell.modelData, point.x, point.y)
                                            }
                                        }
                                        onPositionChanged: mouse => {
                                            if (!(pressedButtons & Qt.LeftButton)) {
                                                return
                                            }
                                            if (!dragging
                                            && Math.hypot(mouse.x - pressedX, mouse.y - pressedY) < dragStartDistance) {
                                                return
                                            }
                                            if (!dragging) {
                                                grid.draggedPage = page.index
                                                grid.draggedEntry = cell.modelData
                                                wasDragged = true
                                            }
                                            const point = mapToItem(content, mouse.x, mouse.y)
                                            grid.updateDrag(point)
                                            if (!cell.folder) {
                                                grid.dragMoved(cell.modelData, icon.source, point.x, point.y)
                                            }
                                        }
                                        onReleased: mouse => {
                                            if (dragging) {
                                                grid.releaseDrag(mapToItem(content, mouse.x, mouse.y))
                                            }
                                        }
                                        onCanceled: {
                                            if (dragging) {
                                                grid.clearDrag()
                                                grid.dragGivenUp()
                                            }
                                        }
                                        onClicked: mouse => {
                                            if (wasDragged || mouse.button === Qt.RightButton) {
                                                return
                                            }
                                            if (cell.folder) {
                                                grid.showFolder(cell.modelData, false)
                                            } else {
                                                StartProgram.start(Quickshell, cell.modelData, null)
                                                grid.close()
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // --- The search field ---------------------------------------------

            Image {
                visible: grid.draggedEntry !== null && (grid.dock === null || grid.isFolder(grid.draggedEntry))
                x: grid.dragPosition.x - width / 2
                y: grid.dragPosition.y - height / 2
                width: grid.iconSize * 0.72
                height: width
                opacity: 0.8
                source: !visible ? "" : grid.isFolder(grid.draggedEntry)
                    ? Quickshell.iconPath("folder", "folder") : grid.iconFor(grid.draggedEntry)
            }

            Item {
                id: searchBox
                width: Math.round((grid.searchLooks.width ?? 240) * grid.headerScale)
                height: Math.round((grid.searchLooks.height ?? 28) * grid.headerScale)
                x: Math.round((content.width - width) / 2)
                y: Math.round((grid.searchLooks.top ?? 24) * grid.headerScale)

                Fill {
                    anchors.fill: parent
                    fill: grid.searchLooks.background ?? ({ color: "#00000040", radius: 6 })
                    themeDirectory: grid.themeDirectory
                }
                Image {
                    readonly property var inset: grid.searchLooks.icon_inset ?? [8, 6]
                    visible: grid.searchLooks.icon !== undefined
                    x: Math.round(inset[0] * grid.headerScale)
                    anchors.verticalCenter: parent.verticalCenter
                    source: grid.searchLooks.icon !== undefined
                        ? "file://" + grid.themeDirectory + "/" + grid.searchLooks.icon : ""
                }
                TextInput {
                    id: searchField
                    x: Math.round((grid.searchLooks.text_left ?? 10) * grid.headerScale)
                    width: parent.width - x - 10
                    anchors.verticalCenter: parent.verticalCenter
                    clip: true
                    focus: true
                    color: ThemeValues.color(grid.searchLooks.text_color ?? "#ffffff")
                    font.family: grid.theme.fonts.interface.family
                    font.pixelSize: grid.searchTextSize
                    onTextChanged: {
                        if (grid.openedFolder !== null && text !== "") {
                            grid.closeFolder(true)
                        }
                        grid.jumpToPage(0)
                    }

                    // The field has the keyboard for as long as the grid is
                    // up, so the grid's own keys are handled here.
                    Keys.onEscapePressed: {
                        if (text !== "") {
                            text = ""
                        } else if (grid.openedFolder !== null) {
                            grid.closeFolder()
                        } else {
                            grid.close()
                        }
                    }
                    // Return starts the only application left.
                    onAccepted: {
                        if (grid.openedFolder === null && grid.applications.length === 1) {
                            StartProgram.start(Quickshell, grid.applications[0], null)
                            grid.close()
                        }
                    }
                    Keys.onPressed: event => {
                        // With text typed, the arrow keys move in the text.
                        if (text !== "") {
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
                    visible: searchField.visible
                    onClicked: searchField.forceActiveFocus()
                }

            }

            TextInput {
                id: folderName
                opacity: grid.folderReveal
                enabled: !grid.folderClosing
                visible: grid.openedFolder !== null
                anchors.left: folderPanel.left
                anchors.right: folderPanel.right
                anchors.leftMargin: Math.max(20, grid.rootColumnX(0) + (grid.rootCellWidth - grid.iconSize) / 2)
                anchors.rightMargin: anchors.leftMargin
                y: folderPanel.y + Math.round(7 * grid.headerScale)
                height: searchBox.height
                verticalAlignment: TextInput.AlignVCenter
                clip: true
                selectByMouse: true
                color: searchField.color
                font.family: searchField.font.family
                font.pixelSize: Math.round(searchField.font.pixelSize * 1.28)
                font.bold: true
                onAccepted: grid.saveFolderName()
                Keys.onEscapePressed: grid.closeFolder()
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_PageUp || event.key === Qt.Key_PageDown) {
                        grid.turnPage(event.key === Qt.Key_PageUp ? -1 : 1)
                        event.accepted = true
                    }
                }
            }

            // --- The page dots --------------------------------------------------

            Row {
                visible: grid.pageCount > 1
                readonly property real dotSize: (grid.dotLooks.size ?? 8) * grid.headerScale
                spacing: (grid.dotLooks.pitch ?? 16) * grid.headerScale - dotSize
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
    readonly property int renameId: 4
    readonly property int dissolveId: 5
    readonly property int unfileId: 6

    function openMenu(entry, screenX, screenY) {
        menuEntry = entry
        programMenu.menuX = screenX
        programMenu.menuY = screenY
        const items = [
            { id: openId, label: words.open_label ?? "Open", enabled: true, separator: false,
              checkable: false, checked: false, shortcut: [], children: [] }
        ]
        if (isFolder(entry)) {
            items.push({ id: renameId, label: words.rename_folder_label ?? "Rename Folder", enabled: true,
                         separator: false, checkable: false, checked: false, shortcut: [], children: [] })
            items.push({ id: dissolveId, label: words.dissolve_folder_label ?? "Dissolve Folder", enabled: true,
                         separator: false, checkable: false, checked: false, shortcut: [], children: [] })
            programMenu.items = items
            programMenu.open = true
            return
        }
        if (openedFolder !== null) {
            items.push({ id: unfileId, label: words.remove_from_folder_label ?? "Remove from Folder", enabled: true,
                         separator: false, checkable: false, checked: false, shortcut: [], children: [] })
        }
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
                if (grid.isFolder(entry)) {
                    grid.showFolder(entry, false)
                } else {
                    StartProgram.start(Quickshell, entry, null)
                    grid.close()
                }
            } else if (id === grid.renameId) {
                grid.showFolder(entry, true)
            } else if (id === grid.dissolveId) {
                grid.choices.set("app_grid", "folders", grid.folders.filter(folder => folder.id !== entry.id))
            } else if (id === grid.unfileId) {
                grid.removeFromFolder(entry.id)
            } else if (id === grid.keepId) {
                grid.dock.setKept(entry.id, !grid.dock.keeps(entry.id))
            } else if (id === grid.hideId) {
                // Settings, App Icons shows it again.
                const hidden = grid.choices.value("app_grid", "hidden") ?? []
                grid.choices.set("app_grid", "hidden", hidden.concat([entry.id]))
            }
        }
    }
}
