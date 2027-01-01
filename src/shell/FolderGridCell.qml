// One entry of a folder's grid in the dock: its picture, its name (cut in
// the middle if too long, shown whole on the theme's label_expanded while
// the pointer is on it), and the highlight when the keys chose it. The last
// entry, with no file, opens the folder itself.

import QtQuick
import "ThemeValues.js" as ThemeValues

Item {
    id: cell

    // The FolderGrid this is in.
    required property var folderGrid
    required property var icons
    required property int index
    // The entry, or null for the last one, which opens the folder.
    required property var file

    readonly property var looks: folderGrid.looks

    // Above its neighbours while its whole name shows.
    z: wholeName.visible ? 1 : 0

    Fill {
        anchors.fill: parent
        visible: cell.index === cell.folderGrid.selectedIndex && cell.looks.selection !== undefined
        fill: cell.looks.selection ?? ({})
        themeDirectory: cell.folderGrid.themeDirectory
    }

    readonly property bool hasOwnPicture: file === null && looks.open_image !== undefined
    readonly property real pictureSize: hasOwnPicture
        ? (looks.open_image_size ?? folderGrid.iconSize) * folderGrid.cellScale
        : folderGrid.shownIconSize

    FolderEntryVisual {
        id: entryVisual
        anchors.horizontalCenter: parent.horizontalCenter
        y: (cell.folderGrid.shownIconSize - cell.pictureSize) / 2
        width: cell.pictureSize
        height: cell.pictureSize
        file: cell.file
        icons: cell.icons
        ownPicture: cell.hasOwnPicture ? ("file://" + cell.folderGrid.themeDirectory + "/" + cell.looks.open_image) : ""
        previewFrame: cell.folderGrid.previewFrame
        showPhotoPreview: true
        drawnSize: cell.pictureSize
        opacity: press.pressed ? 0.6 : 1
    }

    FolderGridText {
        id: name
        folderGrid: cell.folderGrid
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.min(implicitWidth, (cell.looks.label_width ?? (cell.folderGrid.cellWidth - 8)) * cell.folderGrid.cellScale)
        elide: Text.ElideMiddle
        y: (cell.looks.label_baseline ?? (cell.folderGrid.iconSize + 16)) * cell.folderGrid.cellScale - baselineOffset
        text: cell.file !== null ? cell.file.name : cell.folderGrid.openLabel
        style: cell.looks.label_shadow_color !== undefined ? Text.Raised : Text.Normal
        styleColor: ThemeValues.color(cell.looks.label_shadow_color ?? "#00000000")
    }

    // The whole name, while the pointer is on an entry whose name is cut short.
    readonly property var expandedLooks: looks.label_expanded ?? null
    Item {
        id: wholeName
        visible: press.containsMouse && name.truncated && cell.expandedLooks !== null
        readonly property real padding: cell.expandedLooks?.padding ?? 8
        width: wholeText.implicitWidth + 2 * padding
        height: cell.expandedLooks?.height ?? (wholeText.implicitHeight + 4)
        // Centred on the entry, but moved in rather than cut off at the box's sides.
        x: Math.max(cell.folderGrid.sidePadding / 2 - cell.x,
                    Math.min(cell.folderGrid.width - cell.folderGrid.sidePadding / 2 - width - cell.x,
                             (cell.width - width) / 2))
        y: Math.round(name.y + name.height / 2 - height / 2)

        Fill {
            anchors.fill: parent
            fill: cell.expandedLooks?.fill ?? ({})
            themeDirectory: cell.folderGrid.themeDirectory
        }
        FolderGridText {
            id: wholeText
            folderGrid: cell.folderGrid
            anchors.centerIn: parent
            text: name.text
            color: ThemeValues.color(cell.expandedLooks?.text_color ?? "#000000")
        }
    }

    property string dragPicture: ""
    property string resolvedDragPath: ""
    function resetDragProxy() {
        dragProxy.x = Math.round((cell.width - cell.pictureSize) / 2)
        dragProxy.y = Math.round((cell.folderGrid.shownIconSize - cell.pictureSize) / 2)
    }

    Item {
        id: dragProxy
        x: Math.round((cell.width - cell.pictureSize) / 2)
        y: Math.round((cell.folderGrid.shownIconSize - cell.pictureSize) / 2)
        width: cell.pictureSize
        height: cell.pictureSize
        readonly property string filePath: cell.resolvedDragPath
        readonly property bool draggable: cell.file !== null && cell.file.entries === undefined
        Drag.active: press.drag.active && filePath !== ""
        Drag.dragType: Drag.Automatic
        Drag.supportedActions: Qt.CopyAction | Qt.MoveAction | Qt.LinkAction
        Drag.mimeData: filePath !== "" ? ({
            "text/uri-list": "file://" + encodeURI(filePath).replace(/#/g, "%23").replace(/\?/g, "%3F") + "\r\n",
            "text/plain": filePath
        }) : ({})
        Drag.imageSource: cell.dragPicture !== "" ? cell.dragPicture
            : (entryVisual.isPicture ? entryVisual.encodedFileUrl : entryVisual.resolvedIcon)
        Drag.imageSourceSize: Qt.size(Math.max(16, Math.round(width)), Math.max(16, Math.round(height)))
        Drag.hotSpot: Qt.point(width / 2, height / 2)
        Drag.onActiveChanged: {
            if (Drag.active) {
                cell.folderGrid.dragStarted()
            }
        }
        Drag.onDragFinished: {
            cell.resetDragProxy()
            cell.folderGrid.dragFinished()
        }
    }

    MouseArea {
        id: press
        anchors.fill: parent
        hoverEnabled: true
        preventStealing: dragProxy.draggable
        drag.target: dragProxy.draggable ? dragProxy : null
        drag.threshold: Qt.styleHints.startDragDistance
        onPressed: {
            cell.resetDragProxy()
            cell.dragPicture = ""
            if (dragProxy.draggable) {
                const candidate = cell.folderGrid.resolveDragPath
                    ? cell.folderGrid.resolveDragPath(cell.file)
                    : (cell.file?.path ?? "")
                cell.resolvedDragPath = candidate.startsWith("/") ? candidate : ""
                if (cell.resolvedDragPath !== "") {
                    entryVisual.grabToImage(result => { cell.dragPicture = result.url })
                }
            } else {
                cell.resolvedDragPath = ""
            }
        }
        onClicked: cell.folderGrid.open(cell.index)
    }
}
