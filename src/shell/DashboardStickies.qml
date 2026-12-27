import QtQuick
import "ThemeValues.js" as ThemeValues

Item {
    id: root
    width: 225
    height: 206

    property var widgetConfig: ({ text: "", color: "#fef08a" })
    property bool useGridBackdrop: false
    property string themeDir: ""
    signal configChanged(var cfg)

    property bool flipped: false
    readonly property string noteColor: widgetConfig.color ?? "#fef08a"
    readonly property string assetBase: themeDir !== "" ? ("file://" + themeDir + "/images/dashboard/stickies/") : ""

    readonly property var colorChoices: [
        { hex: "#fef08a", img: "yellow.png" },
        { hex: "#bfdbfe", img: "blue.png" },
        { hex: "#bbf7d0", img: "green.png" },
        { hex: "#fbcfe8", img: "pink.png" },
        { hex: "#ddd6fe", img: "purple1.png" },
        { hex: "#fed7aa", img: "orange.png" },
        { hex: "#e5e7eb", img: "grey.png" }
    ]

    function imageForColor(hex) {
        for (const c of colorChoices) {
            if (c.hex === hex) return c.img
        }
        return "yellow.png"
    }

    Item {
        anchors.fill: parent

        Image {
            id: frontPaper
            visible: !root.flipped
            anchors.fill: parent
            source: root.assetBase !== "" ? root.assetBase + root.imageForColor(root.noteColor) : ""
            asynchronous: false
        }
        Image {
            id: backPaper
            visible: root.flipped
            anchors.fill: parent
            source: root.assetBase !== "" ? root.assetBase + "backside.png" : ""
            asynchronous: false
        }

        // Fallback paper if theme lacks extracted Stickies art
        Rectangle {
            visible: (!root.flipped && frontPaper.status !== Image.Ready) || (root.flipped && backPaper.status !== Image.Ready)
            anchors.fill: parent
            radius: 6
            color: root.flipped ? "#2c2c30" : root.noteColor
            border.color: ThemeValues.color("#00000030")
            border.width: 1
        }

        Flickable {
            visible: !root.flipped
            anchors.fill: parent
            anchors.topMargin: 24
            anchors.leftMargin: 16
            anchors.rightMargin: 16
            anchors.bottomMargin: 24
            contentHeight: noteEdit.contentHeight
            clip: true

            TextEdit {
                id: noteEdit
                width: parent.width
                text: widgetConfig.text ?? ""
                color: "#1c1c1e"
                font.pixelSize: 13
                wrapMode: TextEdit.Wrap
                onTextChanged: {
                    if (text !== (widgetConfig.text ?? "")) {
                        saveDebounce.restart()
                    }
                }
            }
        }

        Timer {
            id: saveDebounce
            interval: 400
            onTriggered: root.configChanged({ text: noteEdit.text, color: root.noteColor })
        }

        // Back: color picker
        Column {
            visible: root.flipped
            anchors.centerIn: parent
            spacing: 12

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "Paper Color"
                color: "#ffffff"
                font.pixelSize: 12
                font.bold: true
            }

            Row {
                spacing: 6
                Repeater {
                    model: root.colorChoices
                    Rectangle {
                        required property var modelData
                        width: 22
                        height: 22
                        radius: 4
                        color: modelData.hex
                        border.color: root.noteColor === modelData.hex ? "#ffffff" : ThemeValues.color("#00000040")
                        border.width: root.noteColor === modelData.hex ? 2 : 1

                        Image {
                            visible: root.noteColor === modelData.hex && root.assetBase !== ""
                            anchors.centerIn: parent
                            width: 12
                            height: 12
                            source: root.assetBase !== "" ? root.assetBase + "check.png" : ""
                            asynchronous: false
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.configChanged({ text: noteEdit.text, color: modelData.hex })
                        }
                    }
                }
            }

            Item {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 58
                height: 23

                Image {
                    id: doneImg
                    anchors.fill: parent
                    source: root.assetBase !== "" ? root.assetBase + (doneMouse.pressed ? "done_pressed.png" : "done.png") : ""
                    asynchronous: false
                }
                Rectangle {
                    visible: doneImg.status !== Image.Ready
                    anchors.fill: parent
                    radius: 4
                    color: "#0a84ff"
                    Text {
                        anchors.centerIn: parent
                        text: "Done"
                        color: "#ffffff"
                        font.pixelSize: 11
                        font.bold: true
                    }
                }
                MouseArea {
                    id: doneMouse
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.flipped = false
                }
            }
        }

        // Flip 'i' button
        Item {
            visible: !root.flipped
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.rightMargin: 16
            anchors.bottomMargin: 24
            width: 15
            height: 15

            Image {
                id: infoImg
                anchors.centerIn: parent
                source: root.assetBase !== "" ? root.assetBase + (flipMouse.containsMouse ? "black_rollie.png" : "black_i.png") : ""
                asynchronous: false
            }
            Text {
                visible: infoImg.status !== Image.Ready
                anchors.centerIn: parent
                text: "i"
                color: ThemeValues.color("#00000066")
                font.pixelSize: 10
                font.italic: true
                font.bold: true
            }

            MouseArea {
                id: flipMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.flipped = true
            }
        }
    }
}
