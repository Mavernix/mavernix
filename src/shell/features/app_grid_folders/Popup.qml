// A folder of the application grid as a light, round pane in the middle of
// the screen, with its name above. It grows out of the folder's icon.

import QtQuick
import qs

Item {
    id: popup

    required property var grid

    readonly property real lift: 0
    readonly property real gap: 0
    readonly property real fade: 1 - shown

    readonly property var looks: grid.looks.folder_popup ?? ({})

    // What was open stays drawn until the pane is gone.
    property var folder: null
    property point from
    property real shown: grid.openFolder !== null ? 1 : 0
    Behavior on shown {
        NumberAnimation { duration: popup.looks.duration_ms ?? 220; easing.type: Easing.OutCubic }
    }
    Connections {
        target: popup.grid
        function onOpenFolderChanged() { popup.take() }
    }
    Component.onCompleted: take()
    function take() {
        const open = grid.openFolder
        if (open !== null) {
            folder = open
            from = Qt.point(grid.openFolderPlace.x, grid.openFolderPlace.y + grid.scaledIconSize / 2)
        }
    }

    anchors.fill: parent
    visible: shown > 0

    MouseArea {
        anchors.fill: parent
        enabled: popup.grid.openFolder !== null
        onClicked: popup.grid.closeFolder()
        onWheel: wheel => wheel.accepted = true
    }

    Item {
        anchors.fill: parent
        opacity: popup.shown
        transform: Scale {
            origin { x: popup.from.x; y: popup.from.y }
            xScale: 0.15 + 0.85 * popup.shown
            yScale: xScale
        }

        AppGridFolderTitle {
            anchors { horizontalCenter: pane.horizontalCenter; bottom: pane.top; bottomMargin: 10 }
            width: pane.width
            height: 44
            size: 26
            centered: true
            host: popup.grid
            folder: popup.folder
        }
        Fill {
            id: pane
            anchors.centerIn: parent
            width: Math.min(parent.width - 60, popup.grid.columns * popup.grid.scaledColumnPitch + 60)
            height: page.wantedHeight + 44
            fill: Object.assign({ radius: 26 }, popup.looks.background ?? { color: "#ffffff38" })
            themeDirectory: popup.grid.themeDirectory
            MouseArea {
                anchors.fill: parent
            }
            AppGridFolderPage {
                id: page
                anchors { fill: parent; topMargin: 30; bottomMargin: 14; leftMargin: 20; rightMargin: 20 }
                host: popup.grid
                folder: popup.folder
                showsTitle: false
                titleHeight: 0
                // The name above and, below, the dock stay free.
                mostHeight: popup.height - 2 * Math.max(64, popup.grid.dotsReserve) - 44
            }
        }
    }
}
