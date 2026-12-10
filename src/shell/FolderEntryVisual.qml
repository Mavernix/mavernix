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
    readonly property int decodeSide: Math.max(16, Math.ceil(Math.max(drawnSize, width, height) * dpr))

    readonly property string encodedFileUrl: (file?.path ?? "") !== ""
        ? "file://" + encodeURI(file.path).replace(/#/g, "%23").replace(/\?/g, "%3F")
        : ""

    FramedPicture {
        id: photo
        anchors.fill: parent
        visible: visual.isPicture && !failed
        source: visual.isPicture ? visual.encodedFileUrl : ""
        frame: visual.previewFrame
    }

    Image {
        id: iconImage
        anchors.fill: parent
        visible: !photo.visible
        source: visual.resolvedIcon
        sourceSize: Qt.size(visual.decodeSide, visual.decodeSide)
        fillMode: Image.PreserveAspectFit
        smooth: true
        mipmap: true
        // Never decode image://icon/ off-thread (see FolderGridCell comment).
        asynchronous: !source.toString().startsWith("image://icon/")
    }
}
