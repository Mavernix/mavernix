// The setups as covers standing on a dark, shining floor: the chosen one in
// front, the others turned aside to its left and right. The stage is black
// in every theme, as a cinema is.

import QtQuick

Rectangle {
    id: flow

    required property var window
    readonly property int chosenIndex: Math.max(0, setups.all.findIndex(one => one.name === window.chosenName))
    signal opened()

    // Where the row stands, in covers; it glides after the chosen one.
    property real position: chosenIndex
    Behavior on position {
        enabled: flow.settled
        NumberAnimation { duration: 320; easing.type: Easing.OutCubic }
    }
    // The first list puts the row in its place without a ride.
    property bool settled: false
    Timer {
        interval: 400
        running: setups.all.length > 0
        onTriggered: flow.settled = true
    }

    function choose(index) {
        const setup = setups.all[Math.max(0, Math.min(setups.all.length - 1, index))]
        if (setup !== undefined) {
            window.chosenName = setup.name
        }
    }

    readonly property real coverWidth: Math.min(width * 0.6, (height - 110) * 1.3)
    readonly property real coverHeight: Math.round(coverWidth * 5 / 8)
    readonly property real floorY: Math.round((height - 62) * 0.79)

    color: "#000000"
    clip: true
    focus: true
    Keys.onLeftPressed: choose(chosenIndex - 1)
    Keys.onRightPressed: choose(chosenIndex + 1)
    Keys.onReturnPressed: opened()

    Repeater {
        // Counted, not the list itself: a change then keeps the covers.
        model: setups.all.length

        Item {
            id: cover
            required property int index
            readonly property var setup: setups.all[index]
            // How far from the front, and how much of the turn that makes.
            readonly property real distance: index - flow.position
            readonly property real turn: Math.max(-1, Math.min(1, distance))

            width: flow.coverWidth
            height: flow.coverHeight
            x: flow.width / 2 - width / 2 + turn * flow.coverWidth * 0.52
                + (distance - turn) * flow.coverWidth * 0.24
            y: flow.floorY - height
            z: 100 - Math.abs(distance)
            scale: 1 - 0.2 * Math.abs(turn)
            transformOrigin: Item.Bottom
            transform: Rotation {
                origin { x: cover.width / 2; y: cover.height / 2 }
                axis { x: 0; y: 1; z: 0 }
                angle: -58 * cover.turn
            }

            // Drawn once at full size, so its edges stay smooth when turned.
            Item {
                id: face
                width: parent.width
                height: parent.height
                layer.enabled: true
                layer.smooth: true
                layer.mipmap: true
                SetupPicture {
                    width: parent.width
                    height: parent.height
                    setup: cover.setup
                }
            }
            // The same upside down in the floor, fading away.
            Item {
                y: parent.height + 1
                width: parent.width
                height: parent.height
                ShaderEffectSource {
                    anchors.fill: parent
                    sourceItem: face
                    transform: Scale { origin.y: cover.height / 2; yScale: -1 }
                }
                Rectangle {
                    anchors { fill: parent; margins: -1 }
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#a0000000" }
                        GradientStop { position: 0.55; color: "#ff000000" }
                    }
                }
            }
            // Those aside stand in less light.
            Rectangle {
                anchors.fill: parent
                color: "#000000"
                opacity: 0.35 * Math.abs(cover.turn)
            }

            MouseArea {
                anchors.fill: parent
                onClicked: {
                    flow.forceActiveFocus()
                    flow.choose(cover.index)
                }
                onDoubleClicked: flow.opened()
            }
        }
    }

    // A wheel or two fingers move on by one cover per notch.
    WheelHandler {
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        property real turned: 0
        onWheel: event => {
            turned += Math.abs(event.angleDelta.x) > Math.abs(event.angleDelta.y) ? event.angleDelta.x : event.angleDelta.y
            if (Math.abs(turned) >= 120) {
                flow.choose(flow.chosenIndex - Math.sign(turned))
                turned = 0
            }
        }
    }

    Column {
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 34 }
        spacing: 3
        z: 200
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: flow.window.chosen?.title ?? ""
            color: "#ffffff"
            font.family: flow.window.fontFamily
            font.pixelSize: flow.window.fontSize
            font.bold: true
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: [flow.window.chosenRuns ? flow.window.word("in_use", "In Use") : "",
                   flow.window.chosen?.changed ? flow.window.word("changed", "Changed") : ""].filter(one => one !== "").join(", ") || " "
            color: "#a0a0a0"
            font.family: flow.window.fontFamily
            font.pixelSize: flow.window.smallFontSize
        }
    }

    // The bar under the covers: drag it, or press beside its knob.
    Rectangle {
        id: bar
        visible: setups.all.length > 1
        z: 200
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 12 }
        width: Math.min(360, parent.width * 0.5)
        height: 13
        radius: height / 2
        color: "#1c1c1c"
        border.width: 1
        border.color: "#4a4a4a"
        readonly property real knobWidth: Math.max(40, width / setups.all.length)

        Rectangle {
            x: 1 + flow.position / Math.max(1, setups.all.length - 1) * (bar.width - width - 2)
            y: 1
            width: bar.knobWidth
            height: parent.height - 2
            radius: height / 2
            gradient: Gradient {
                GradientStop { position: 0; color: "#8a8a8a" }
                GradientStop { position: 0.5; color: "#5c5c5c" }
                GradientStop { position: 1; color: "#484848" }
            }
        }
        MouseArea {
            anchors { fill: parent; margins: -4 }
            function follow(x) {
                flow.choose(Math.round((x - bar.knobWidth / 2) / (bar.width - bar.knobWidth) * (setups.all.length - 1)))
            }
            onPressed: mouse => follow(mouse.x)
            onPositionChanged: mouse => follow(mouse.x)
        }
    }
}
