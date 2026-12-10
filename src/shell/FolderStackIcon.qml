// A stack of up to 4 folder entries layered back-to-front like OS X Mavericks:
// entry[0] sits at the bottom-front, with entries[1..3] stepping cleanly upward
// behind it with slight scale perspective and subtle separation shadow.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects

Item {
    id: stack

    // Ordered front-to-back (index 0 is frontmost).
    required property var entries
    required property var icons
    property var previewFrame: null
    property bool showPhotoPreview: true
    // Fixed logical pixel square to lay out at before scaling; keeps MultiEffect
    // shadow buffers from rebuilding every frame during dock magnification.
    property real drawnWidth: Math.max(width, height)
    property bool shadowEnabled: true
    property real pressedDarken: 1.0
    property bool pressed: false

    readonly property int count: Math.min(4, entries ? entries.length : 0)
    readonly property real box: Math.max(1, drawnWidth)
    readonly property real shrink: box > 0 ? width / box : 1

    Item {
        id: drawn
        width: stack.box
        height: stack.box
        transform: Scale {
            xScale: stack.shrink
            yScale: stack.shrink
        }

        layer.enabled: stack.pressed && stack.pressedDarken < 1
        layer.effect: MultiEffect {
            colorization: 1 - stack.pressedDarken
            colorizationColor: "black"
        }

        Repeater {
            // Render back-to-front so index 0 paints last and sits in front.
            model: stack.count

            Item {
                id: layerItem
                required property int index
                readonly property int depth: stack.count - 1 - index
                readonly property var entry: stack.entries[depth]

                readonly property real frontScale: stack.count === 1 ? 0.90 : 0.86 - (stack.count - 2) * 0.02
                readonly property real sizeStep: stack.count === 2 ? 0.10 : 0.08 - Math.max(0, stack.count - 3) * 0.01
                readonly property real riseStep: stack.count === 2 ? 0.15 : 0.13 - Math.max(0, stack.count - 3) * 0.02

                readonly property real itemScale: Math.max(0.55, frontScale - depth * sizeStep)
                readonly property real itemSide: stack.box * itemScale
                readonly property real bottomOffset: stack.box * depth * riseStep

                width: itemSide
                height: itemSide
                x: (stack.box - width) / 2
                y: stack.box - bottomOffset - height
                z: stack.count - depth

                FolderEntryVisual {
                    id: visual
                    anchors.fill: parent
                    file: layerItem.entry
                    icons: stack.icons
                    previewFrame: stack.previewFrame
                    showPhotoPreview: stack.showPhotoPreview
                    drawnSize: layerItem.itemSide
                }

                // Cast a subtle separation shadow around front layers onto layers behind.
                layer.enabled: stack.shadowEnabled && layerItem.depth < stack.count - 1
                layer.effect: MultiEffect {
                    shadowEnabled: true
                    shadowColor: "#75000000"
                    shadowBlur: 0.3
                    shadowVerticalOffset: 0
                    shadowHorizontalOffset: 0
                }
            }
        }
    }
}
