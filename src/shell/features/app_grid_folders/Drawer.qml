// A folder of the application grid as a drawer: the rows part under it, and
// a dark band opens between them with a notch that points at the folder.

import QtQuick
import QtQuick.Shapes
import qs
import "../../ThemeValues.js" as ThemeValues

Item {
    id: drawer

    required property var grid

    readonly property real lift: shown * Math.max(0, naturalTop + band.wantedHeight - lowestEdge)
    readonly property real gap: shown * band.wantedHeight
    readonly property real fade: 1 - 0.55 * shown

    readonly property var looks: grid.looks.folder_drawer ?? ({})
    readonly property real notch: 14

    // What was open stays drawn until the drawer is shut.
    property var folder: null
    property real folderX: 0
    property real naturalTop: 0
    property real shown: grid.openFolder !== null ? 1 : 0
    Behavior on shown {
        NumberAnimation { duration: drawer.looks.duration_ms ?? 260; easing.type: Easing.InOutQuad }
    }
    Connections {
        target: drawer.grid
        function onOpenFolderChanged() { drawer.take() }
    }
    Component.onCompleted: take()
    function take() {
        const open = grid.openFolder
        if (open !== null) {
            folder = open
            folderX = grid.openFolderPlace.x
            naturalTop = grid.openFolderPlace.y + grid.scaledRowPitch - notch
        }
    }

    // The dots and, on a short screen, the dock stay free.
    readonly property real lowestEdge: height - grid.dotsReserve

    anchors.fill: parent
    visible: shown > 0

    MouseArea {
        anchors.fill: parent
        enabled: drawer.grid.openFolder !== null
        onClicked: drawer.grid.closeFolder()
        onWheel: wheel => wheel.accepted = true
    }

    Item {
        id: band
        readonly property real wantedHeight: page.wantedHeight + drawer.notch + 20
        y: Math.round(drawer.naturalTop - drawer.lift)
        width: parent.width
        height: Math.round(wantedHeight * drawer.shown)
        clip: true

        MouseArea {
            anchors.fill: parent
        }
        Shape {
            id: shape
            width: band.width
            height: band.height
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                fillColor: ThemeValues.color(drawer.looks.color ?? "#15181dcc")
                strokeColor: ThemeValues.color(drawer.looks.edge_color ?? "#ffffff40")
                strokeWidth: 1
                startX: -2
                startY: drawer.notch
                PathLine { x: drawer.folderX - drawer.notch; y: drawer.notch }
                PathLine { x: drawer.folderX; y: 1 }
                PathLine { x: drawer.folderX + drawer.notch; y: drawer.notch }
                PathLine { x: shape.width + 2; y: drawer.notch }
                PathLine { x: shape.width + 2; y: shape.height - 1 }
                PathLine { x: -2; y: shape.height - 1 }
                PathLine { x: -2; y: drawer.notch }
            }
        }
        // It lies deeper than the icons around it.
        Rectangle {
            y: drawer.notch + 1
            width: parent.width
            height: 14
            gradient: Gradient {
                GradientStop { position: 0; color: "#70000000" }
                GradientStop { position: 1; color: "#00000000" }
            }
        }
        Rectangle {
            y: parent.height - height - 1
            width: parent.width
            height: 10
            gradient: Gradient {
                GradientStop { position: 0; color: "#00000000" }
                GradientStop { position: 1; color: "#50000000" }
            }
        }
        AppGridFolderPage {
            id: page
            y: drawer.notch + 6
            width: parent.width
            height: wantedHeight
            host: drawer.grid
            folder: drawer.folder
            titleHeight: Math.round(46 * drawer.grid.gridScale)
            // The folder's own row stays in view above it.
            mostHeight: drawer.lowestEdge - drawer.grid.scaledRowPitch - drawer.notch - 20
        }
    }
}
