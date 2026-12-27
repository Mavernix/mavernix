// Adds macOS-like kinetic momentum after a trackpad two-finger scroll
// (Qt.ScrollEnd) on a Flickable, which Qt Quick only does for touch drags.

import QtQuick

WheelHandler {
    id: handler

    // Children inside Flickable are parented to Flickable.contentItem, so walk up one level when needed.
    property Flickable flickable: (parent as Flickable) ?? (parent?.parent as Flickable) ?? null
    property real minFlickVelocity: 100
    property real maxFlickVelocity: 2600
    property real deceleration: 1600

    signal scrollStarted()
    signal scrollSettled()

    acceptedDevices: PointerDevice.TouchPad
    enabled: flickable !== null && flickable.interactive && flickable.contentHeight > flickable.height

    property real velocityY: 0
    property double lastMoveMs: 0
    property double gestureStartMs: 0
    property bool scrolling: false

    Component.onCompleted: {
        if (flickable) {
            flickable.flickDeceleration = deceleration
            flickable.maximumFlickVelocity = maxFlickVelocity
        }
    }

    onWheel: event => {
        event.accepted = true
        const now = Date.now()
        if (event.phase === Qt.ScrollBegin || (now - lastMoveMs) > 150) {
            flickable.cancelFlick()
            velocityY = 0
            gestureStartMs = now
            scrolling = true
            scrollStarted()
        }

        // Some devices count as a touchpad yet scroll in steps, without pixels.
        const dy = event.pixelDelta.y !== 0 ? event.pixelDelta.y : event.angleDelta.y / 2
        if (dy !== 0) {
            flickable.cancelFlick()
            const maxY = Math.max(0, flickable.contentHeight - flickable.height)
            flickable.contentY = Math.max(0, Math.min(maxY, flickable.contentY - dy))

            const hasPrev = lastMoveMs > 0 && (now - lastMoveMs) <= 150
            const refMs = hasPrev ? lastMoveMs : gestureStartMs
            const dtSec = Math.max(0.006, Math.min(0.1, (now - refMs) / 1000))
            const instVy = dy / dtSec
            velocityY = hasPrev ? (0.65 * instVy + 0.35 * velocityY) : instVy
            lastMoveMs = now
        }

        if (event.phase === Qt.ScrollEnd) {
            scrolling = false
            const stale = (now - lastMoveMs) > 90
            const vy = stale ? 0 : Math.max(-maxFlickVelocity, Math.min(maxFlickVelocity, velocityY))
            velocityY = 0
            if (Math.abs(vy) >= minFlickVelocity) {
                flickable.flick(0, vy)
            } else {
                scrollSettled()
            }
        }
    }
}
