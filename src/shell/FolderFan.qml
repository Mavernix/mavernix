// A folder's contents as a fan rising from its dock tile, each file an icon
// with its name beside it, then one entry that opens the folder (and says
// how many files are not shown). Looks: the theme's [dock.folder.fan]
// (docs/themes/, "Folders in the dock"). (0, 0) is the middle of the first
// icon's bottom edge.

import QtQuick
import Quickshell
import "ThemeValues.js" as ThemeValues

Item {
    id: fan

    property var sharedIcons: null
    Loader {
        id: localIconsLoader
        active: fan.sharedIcons === null
        sourceComponent: IconSource {}
    }
    readonly property var activeIcons: fan.sharedIcons ?? localIconsLoader.item

    required property var settings

    // { name, path, icon, genericIcon } each, from FolderContents.
    property var entries: []
    // The last entry's name when all files show, and when some do not.
    property string openLabel: ""
    property string moreLabel: "%1"
    property var resolveDragPath: null
    // How far the fan has risen out of its tile, from 0 to 1.
    property real shown: 1
    property real freeHeight: 800
    property real freeWidth: 1280
    property real anchorScreenX: 640

    signal fileChosen(string path)
    signal folderChosen()
    signal dragStarted()
    signal dragFinished()

    readonly property var looks: settings.theme.dock.folder?.fan ?? ({})
    readonly property var labelLooks: looks.label ?? settings.theme.dock.label
    readonly property var font: settings.theme.fonts.dock_folder ?? settings.theme.fonts.interface
    readonly property var previewFrame: settings.theme.desktop?.icons?.preview_frame ?? null
    readonly property string themeDirectory: settings.theme_directory

    readonly property real baseIconSize: looks.icon_size ?? 64
    readonly property real basePitch: looks.pitch ?? (baseIconSize + 4)
    readonly property real minFitScale: 0.72
    // Allow at least 16 entries (or higher if theme requests) fitted within freeHeight.
    readonly property int hardCap: Math.max(looks.most_entries ?? 16, 16)
    readonly property int wantedEntries: Math.min(entries.length + 1, hardCap)
    readonly property int maxFitting: freeHeight > 0
        ? Math.max(2, Math.floor((freeHeight - 16) / (basePitch * minFitScale)))
        : hardCap
    readonly property int totalShownEntries: Math.max(1, Math.min(wantedEntries, maxFitting))
    readonly property int shownFiles: Math.max(0, Math.min(entries.length, totalShownEntries - 1))
    readonly property int hiddenFiles: entries.length - shownFiles

    readonly property real fanScale: freeHeight > 0 && totalShownEntries > 0
        ? Math.max(minFitScale, Math.min(1.0, (freeHeight - 16) / (totalShownEntries * basePitch)))
        : 1.0
    readonly property real iconSize: baseIconSize * fanScale
    readonly property real pitch: basePitch * fanScale

    // In degrees; 0 gives a straight column. Bend left if too close to right screen edge.
    readonly property real rawTurnPerEntry: looks.turn_per_entry ?? 0
    readonly property real turnPerEntry: {
        if (rawTurnPerEntry === 0) {
            return 0
        }
        const totalAngle = (totalShownEntries - 1) * Math.abs(rawTurnPerEntry) * Math.PI / 180
        const radius = pitch / Math.sin(Math.abs(rawTurnPerEntry) * Math.PI / 180)
        const reachX = radius * (1 - Math.cos(totalAngle))
        if (anchorScreenX + reachX + iconSize / 2 > freeWidth - 16) {
            return -rawTurnPerEntry
        }
        return rawTurnPerEntry
    }
    readonly property real maxLabelWidth: looks.label_width ?? 240
    readonly property real labelGap: looks.label_gap ?? 5
    readonly property bool labelsOnRight: anchorScreenX - iconSize / 2 - labelGap - maxLabelWidth < 16

    // The middle and turn of the entry at a place along the fan (fractional
    // while it rises). The entries lie on an arc, like spokes of a circle.
    function placeAt(position) {
        const turn = position * turnPerEntry
        if (turnPerEntry === 0) {
            return { x: 0, y: -(position + 0.5) * pitch, turn: 0 }
        }
        const step = turnPerEntry * Math.PI / 180
        const radius = pitch / Math.sin(step)
        return {
            x: radius * (1 - Math.cos(position * step)),
            y: -pitch / 2 - radius * Math.sin(position * step),
            turn: turn
        }
    }

    Repeater {
        model: fan.shownFiles + 1

        Item {
            id: entry
            required property int index
            readonly property var file: index < fan.shownFiles ? fan.entries[index] : null
            readonly property var place: fan.placeAt(index * fan.shown)

            // A point at the entry's middle; icon and name turn around it.
            x: place.x
            y: place.y
            rotation: place.turn
            antialiasing: true
            scale: 0.75 + 0.25 * fan.shown
            // Become solid promptly after leaving the dock to prevent translucent smearing.
            opacity: Math.min(1, fan.shown * 3.5)

            readonly property bool hasOwnPicture: file === null && fan.looks.open_image !== undefined
            readonly property real pictureSize:
                (hasOwnPicture ? (fan.looks.open_image_size ?? fan.baseIconSize) * fan.fanScale : fan.iconSize)

            FolderEntryVisual {
                id: entryVisual
                x: -width / 2
                y: -height / 2
                width: entry.pictureSize
                height: entry.pictureSize
                file: entry.file
                icons: fan.activeIcons
                ownPicture: entry.hasOwnPicture ? ("file://" + fan.themeDirectory + "/" + fan.looks.open_image) : ""
                previewFrame: fan.previewFrame
                showPhotoPreview: true
                drawnSize: entry.pictureSize
                opacity: press.pressed ? 0.6 : 1
            }

            Rectangle {
                id: bubble
                width: name.width + 2 * (fan.labelLooks.padding ?? 8)
                height: fan.labelLooks.height ?? 20
                radius: height / 2
                color: ThemeValues.color(fan.labelLooks.background)
                x: fan.labelsOnRight
                    ? (fan.iconSize / 2 + fan.labelGap)
                    : (-fan.iconSize / 2 - fan.labelGap - width)
                y: -height / 2 - (fan.looks.label_lift ?? 0)
                opacity: Math.max(0, Math.min(1, (fan.shown - 0.2) / 0.55))

                Text {
                    id: name
                    anchors.centerIn: parent
                    width: Math.min(implicitWidth, fan.maxLabelWidth)
                    elide: Text.ElideMiddle
                    text: {
                        if (entry.file !== null) {
                            return entry.file.name
                        }
                        return fan.hiddenFiles > 0 ? fan.moreLabel.arg(fan.hiddenFiles) : fan.openLabel
                    }
                    color: ThemeValues.color(fan.labelLooks.text_color)
                    font.family: fan.font.family
                    font.pixelSize: fan.font.size
                    font.bold: fan.font.bold ?? false
                }
            }

            property string dragPicture: ""
            property string resolvedDragPath: ""
            function resetDragProxy() {
                dragProxy.x = -entry.pictureSize / 2
                dragProxy.y = -entry.pictureSize / 2
            }

            Item {
                id: dragProxy
                x: -entry.pictureSize / 2
                y: -entry.pictureSize / 2
                width: entry.pictureSize
                height: entry.pictureSize
                readonly property string filePath: entry.resolvedDragPath
                readonly property bool draggable: entry.file !== null && entry.file.entries === undefined
                Drag.active: press.drag.active && filePath !== ""
                Drag.dragType: Drag.Automatic
                Drag.supportedActions: Qt.CopyAction | Qt.MoveAction | Qt.LinkAction
                Drag.mimeData: filePath !== "" ? ({
                    "text/uri-list": "file://" + encodeURI(filePath).replace(/#/g, "%23").replace(/\?/g, "%3F") + "\r\n",
                    "text/plain": filePath
                }) : ({})
                Drag.imageSource: entry.dragPicture !== "" ? entry.dragPicture
                    : (entryVisual.isPicture ? entryVisual.encodedFileUrl : entryVisual.resolvedIcon)
                Drag.imageSourceSize: Qt.size(Math.max(16, Math.round(width)), Math.max(16, Math.round(height)))
                Drag.hotSpot: Qt.point(width / 2, height / 2)
                Drag.onActiveChanged: {
                    if (Drag.active) {
                        fan.dragStarted()
                    }
                }
                Drag.onDragFinished: {
                    entry.resetDragProxy()
                    fan.dragFinished()
                }
            }

            MouseArea {
                id: press
                x: Math.min(-fan.iconSize / 2, bubble.x)
                y: -fan.iconSize / 2
                width: Math.max(fan.iconSize / 2, bubble.x + bubble.width) - x
                height: fan.iconSize
                preventStealing: dragProxy.draggable
                drag.target: dragProxy.draggable ? dragProxy : null
                drag.threshold: Qt.styleHints.startDragDistance
                onPressed: {
                    entry.resetDragProxy()
                    entry.dragPicture = ""
                    if (dragProxy.draggable) {
                        const candidate = fan.resolveDragPath
                            ? fan.resolveDragPath(entry.file)
                            : (entry.file?.path ?? "")
                        entry.resolvedDragPath = candidate.startsWith("/") ? candidate : ""
                        if (entry.resolvedDragPath !== "") {
                            entryVisual.grabToImage(result => { entry.dragPicture = result.url })
                        }
                    } else {
                        entry.resolvedDragPath = ""
                    }
                }
                onClicked: {
                    if (entry.file !== null) {
                        // A fan cannot open a folder inside; the folder's own place can.
                        if (entry.file.entries !== undefined) {
                            fan.folderChosen()
                        } else {
                            fan.fileChosen(entry.file.path)
                        }
                    } else {
                        fan.folderChosen()
                    }
                }
            }
        }
    }
}
