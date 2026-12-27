// Draws a theme "fill" behind whatever it is placed in: a plain colour, a
// top-to-bottom gradient, or a picture that stretches (docs/themes/,
// "Fills").
//
// Usage:  Fill { anchors.fill: parent; fill: theme.panel.background; themeDirectory: ... }

import QtQuick
import QtQuick.Effects
import "ThemeValues.js" as ThemeValues

Item {
    id: root

    // The fill as written in the theme, e.g. { color: "#e0e0e0" }.
    property var fill: ({})
    property string themeDirectory: ""

    // How round each corner is: top left, top right, bottom right, bottom left.
    // Given only by a box some of whose corners are square whatever the fill.
    property var corners: [fill.radius ?? 0, fill.radius ?? 0, fill.radius ?? 0, fill.radius ?? 0]

    readonly property bool isColor: fill.color !== undefined
    readonly property bool isGradient: fill.gradient !== undefined
    readonly property bool isImage: fill.image !== undefined

    Rectangle {
        anchors.fill: parent
        visible: root.isColor
        color: root.isColor ? ThemeValues.color(root.fill.color) : "transparent"
        topLeftRadius: root.corners[0]
        topRightRadius: root.corners[1]
        bottomRightRadius: root.corners[2]
        bottomLeftRadius: root.corners[3]
    }

    // Gradient. QML wants its colour stops as objects, and a theme can have
    // any number of them, so they are created to match when the fill is set.
    Rectangle {
        id: gradientBox
        anchors.fill: parent
        visible: root.isGradient
        topLeftRadius: root.corners[0]
        topRightRadius: root.corners[1]
        bottomRightRadius: root.corners[2]
        bottomLeftRadius: root.corners[3]
        gradient: Gradient {
            id: gradientStops
        }

        Component {
            id: stopTemplate
            GradientStop {}
        }

        function rebuildStops() {
            if (!root.isGradient) {
                gradientStops.stops = []
                return
            }

            const positions = ThemeValues.gradientPositions(root.fill)
            const stops = []
            for (let index = 0; index < root.fill.gradient.length; index++) {
                stops.push(stopTemplate.createObject(gradientStops, {
                    position: positions[index],
                    color: ThemeValues.color(root.fill.gradient[index])
                }))
            }
            gradientStops.stops = stops
        }

        Component.onCompleted: rebuildStops()
        Connections {
            target: root
            function onFillChanged() { gradientBox.rebuildStops() }
        }
    }

    // fit = "cover": scaled to fill both directions, the overhang cut off.
    readonly property bool coversArea: isImage && fill.fit === "cover"

    // Relative to the theme, unless the fill gives a full path.
    readonly property string imageAddress: isImage ? addressOf(fill.image) : ""
    function addressOf(picture) {
        return "file://" + (picture.startsWith("/") ? "" : themeDirectory + "/") + picture
    }

    readonly property bool failed: coverPicture.status === Image.Error
    // Drawn as it will be: false only while a covering picture is still read.
    readonly property bool ready: !coversArea || coverPicture.status === Image.Ready || failed

    Image {
        id: coverPicture
        anchors.fill: parent
        visible: root.coversArea
        // A wallpaper file can be far larger than the screen; decode it at
        // the size it is shown at instead of holding all of it in memory.
        // Not before there is a size: a size of 0 means the file's own, and a
        // window not yet shown (the app grid, the lock screen) has none.
        source: root.coversArea && width > 0 && height > 0 ? root.imageAddress : ""
        fillMode: Image.PreserveAspectCrop
        sourceSize.width: width
        sourceSize.height: height
        asynchronous: true
    }

    // A stretched picture: `slice` edges keep their size. Qt picks an
    // "@2x" file by itself on double-density displays.
    BorderImage {
        anchors.fill: parent
        visible: root.isImage && !root.coversArea
        source: visible ? root.imageAddress : ""

        // `slice` in a theme is top, right, bottom, left.
        readonly property var slice: root.fill.slice ?? [0, 0, 0, 0]
        border.top: slice[0]
        border.right: slice[1]
        border.bottom: slice[2]
        border.left: slice[3]
    }

    // The texture, repeated from the top left. Only a plainly laid one: the
    // other ways to blend it need the pixels underneath, which only the
    // window frame's painter has.
    readonly property bool hasTexture: fill.overlay !== undefined && (fill.overlay.blend ?? "normal") === "normal"
    readonly property bool isRounded: corners.some(radius => radius > 0)
    Loader {
        anchors.fill: parent
        active: root.hasTexture
        opacity: root.fill.overlay?.opacity ?? 1
        sourceComponent: Item {
            Item {
                id: texture
                anchors.fill: parent
                clip: true
                layer.enabled: root.isRounded
                layer.effect: MultiEffect {
                    maskEnabled: true
                    maskSource: textureShape
                    maskThresholdMin: 0.5
                    maskSpreadAtMin: 1
                }
                Image {
                    anchors.fill: parent
                    source: root.hasTexture ? root.addressOf(root.fill.overlay.image) : ""
                    fillMode: Image.Tile
                    horizontalAlignment: Image.AlignLeft
                    verticalAlignment: Image.AlignTop
                }
            }
            Rectangle {
                id: textureShape
                anchors.fill: parent
                visible: false
                layer.enabled: root.isRounded
                topLeftRadius: root.corners[0]
                topRightRadius: root.corners[1]
                bottomRightRadius: root.corners[2]
                bottomLeftRadius: root.corners[3]
            }
        }
    }

    // Drawn over the fill rather than on its Rectangle so a translucent border
    // still has the fill's tint and blur behind it instead of an unblurred gap.
    Rectangle {
        anchors.fill: parent
        visible: (root.isColor || root.isGradient) && (root.fill.border?.width ?? 0) > 0
        color: "transparent"
        topLeftRadius: root.corners[0]
        topRightRadius: root.corners[1]
        bottomRightRadius: root.corners[2]
        bottomLeftRadius: root.corners[3]
        border.width: root.fill.border?.width ?? 0
        border.color: root.fill.border !== undefined ? ThemeValues.color(root.fill.border.color) : "transparent"
    }
}
