// The visual for one folder entry (icon or image thumbnail), shared across the
// dock's stack icon, folder fan, and folder grid.

import QtQuick

Item {
    id: visual

    required property var file
    required property var icons
    property string ownPicture: ""
    property var previewFrame: null
    property bool showPhotoPreview: true
    // Largest pixel width the visual is decoded at; scaled smoothly when magnified.
    property real drawnSize: Math.max(width, height)

    readonly property bool isFolderEntry: file !== null && (file.entries !== undefined || (file.isFolder ?? false))
    readonly property bool isPicture: showPhotoPreview && file !== null && !isFolderEntry
        && (file.icon ?? "").startsWith("image-") && (file.path ?? "") !== ""
    readonly property url resolvedIcon: {
        if (ownPicture !== "") {
            return ownPicture
        }
        if (file === null) {
            return icons.path("folder-open")
        }
        return icons.forFolderEntry(file)
    }
    readonly property real dpr: Screen.devicePixelRatio > 0 ? Screen.devicePixelRatio : 1
    // Depend only on drawnSize so transient width/height layout steps do not
    // trigger duplicate icon decodes (e.g. 16x16, 16x100, 100x100).
    readonly property int decodeSide: drawnSize > 0 ? Math.max(16, Math.ceil(drawnSize * dpr)) : 0

    readonly property string encodedFileUrl: (file?.path ?? "") !== ""
        ? "file://" + encodeURI(file.path).replace(/#/g, "%23").replace(/\?/g, "%3F")
        : ""

    readonly property bool photoFailed: photoLoader.item?.failed ?? false

    Loader {
        id: photoLoader
        anchors.fill: parent
        active: visual.isPicture
        visible: active && !visual.photoFailed
        sourceComponent: FramedPicture {
            source: visual.encodedFileUrl
            frame: visual.previewFrame
        }
    }

    Image {
        id: iconImage
        anchors.fill: parent
        visible: !photoLoader.visible
        source: visual.decodeSide > 0 ? visual.resolvedIcon : ""
        sourceSize: Qt.size(visual.decodeSide, visual.decodeSide)
        fillMode: Image.PreserveAspectFit
        smooth: true
        mipmap: true
        // Never decode image://icon/ off-thread (see FolderGridCell comment).
        asynchronous: !source.toString().startsWith("image://icon/")
    }
}
