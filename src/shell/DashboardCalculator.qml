import QtQuick
import "ThemeValues.js" as ThemeValues

Item {
    id: root
    width: 172
    height: 248

    property var widgetConfig: ({})
    property bool useGridBackdrop: false
    property string themeDir: ""
    signal configChanged(var cfg)

    property string display: "0"
    property double stored: 0
    property string op: ""
    property bool clearNext: false
    property double memory: 0

    readonly property string assetBase: themeDir !== "" ? ("file://" + themeDir + "/images/dashboard/calculator/") : ""

    function press(key) {
        if (key >= "0" && key <= "9") {
            if (clearNext || display === "0") {
                display = key
                clearNext = false
            } else if (display.length < 11) {
                display += key
            }
            return
        }
        if (key === ".") {
            if (clearNext) {
                display = "0."
                clearNext = false
            } else if (!display.includes(".")) {
                display += "."
            }
            return
        }
        if (key === "c") {
            display = "0"
            stored = 0
            op = ""
            clearNext = false
            return
        }
        if (key === "mc") { memory = 0; return }
        if (key === "m+") { memory += parseFloat(display) || 0; clearNext = true; return }
        if (key === "m-") { memory -= parseFloat(display) || 0; clearNext = true; return }
        if (key === "mr") { display = String(Number(memory.toPrecision(10))); clearNext = true; return }
        if (key === "=") {
            compute()
            op = ""
            clearNext = true
            return
        }
        if (op !== "" && !clearNext) compute()
        else stored = parseFloat(display)
        op = key
        clearNext = true
    }

    function compute() {
        const cur = parseFloat(display)
        if (isNaN(cur)) return
        let res = cur
        if (op === "+") res = stored + cur
        else if (op === "−") res = stored - cur
        else if (op === "×") res = stored * cur
        else if (op === "÷") res = cur === 0 ? NaN : stored / cur
        stored = res
        display = isNaN(res) ? "Error" : String(Number(res.toPrecision(10)))
    }

    // Calculator widget layout (172x248)
    Item {
        id: artCalc
        anchors.fill: parent
        visible: calcBackdrop.status === Image.Ready

        Image {
            id: calcBackdrop
            anchors.fill: parent
            source: root.assetBase !== "" ? root.assetBase + "Calculator.png" : ""
            asynchronous: false
        }

        Image {
            x: 13
            y: 8
            width: 145
            height: 35
            source: root.assetBase !== "" ? root.assetBase + "lcd-backlight.png" : ""
            asynchronous: false
        }

        Text {
            x: 22
            y: 13
            width: 128
            height: 26
            horizontalAlignment: Text.AlignRight
            verticalAlignment: Text.AlignVCenter
            text: root.display
            color: "#1a4b68"
            font.pixelSize: 22
            font.weight: Font.Medium
            elide: Text.ElideLeft
        }

        Repeater {
            model: [
                { key: "m+", img: "m+", x: 16, y: 52, w: 28, h: 25 },
                { key: "m-", img: "m-", x: 44, y: 52, w: 28, h: 25 },
                { key: "mc", img: "mc", x: 72, y: 52, w: 28, h: 25 },
                { key: "mr", img: "mr", x: 100, y: 52, w: 28, h: 25 },
                { key: "÷", img: "div", x: 130, y: 52, w: 26, h: 25, opKey: "÷" },
                { key: "7", img: "7", x: 16, y: 77, w: 38, h: 38 },
                { key: "8", img: "8", x: 54, y: 77, w: 38, h: 38 },
                { key: "9", img: "9", x: 92, y: 77, w: 38, h: 38 },
                { key: "×", img: "mult", x: 131, y: 79, w: 25, h: 28, opKey: "×" },
                { key: "4", img: "4", x: 16, y: 115, w: 38, h: 38 },
                { key: "5", img: "5", x: 54, y: 115, w: 38, h: 38 },
                { key: "6", img: "6", x: 92, y: 115, w: 38, h: 38 },
                { key: "−", img: "sub", x: 131, y: 109, w: 25, h: 28, opKey: "−" },
                { key: "1", img: "1", x: 16, y: 153, w: 38, h: 38 },
                { key: "2", img: "2", x: 54, y: 153, w: 38, h: 38 },
                { key: "3", img: "3", x: 92, y: 153, w: 38, h: 38 },
                { key: "+", img: "add", x: 131, y: 139, w: 25, h: 28, opKey: "+" },
                { key: "0", img: "0", x: 16, y: 191, w: 38, h: 37 },
                { key: ".", img: "decimal", x: 54, y: 191, w: 38, h: 37 },
                { key: "c", img: "c", x: 92, y: 191, w: 38, h: 37 },
                { key: "=", img: "equal", x: 131, y: 170, w: 25, h: 56 }
            ]

            Image {
                required property var modelData
                x: modelData.x
                y: modelData.y
                width: modelData.w
                height: modelData.h
                source: {
                    if (root.assetBase === "") return ""
                    if (btnMouse.pressed) return root.assetBase + "d" + modelData.img + ".png"
                    if (modelData.opKey && root.op === modelData.opKey) return root.assetBase + "a" + modelData.img + ".png"
                    return root.assetBase + modelData.img + ".png"
                }
                asynchronous: false

                MouseArea {
                    id: btnMouse
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.press(modelData.key)
                }
            }
        }
    }

    // Fallback drawn bezel if theme lacks extracted widget art
    Rectangle {
        visible: calcBackdrop.status !== Image.Ready
        anchors.fill: parent
        radius: 12
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#f28a24" }
            GradientStop { position: 1.0; color: "#d46208" }
        }
        border.color: ThemeValues.color("#ffffff55")
        border.width: 1

        Rectangle {
            anchors.fill: parent
            anchors.margins: 7
            radius: 7
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#e8eaed" }
                GradientStop { position: 1.0; color: "#cfd3d8" }
            }
            border.color: ThemeValues.color("#00000038")
            border.width: 1

            Column {
                anchors.fill: parent
                anchors.margins: 8
                spacing: 8

                Rectangle {
                    width: parent.width
                    height: 34
                    radius: 5
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: "#aebaa0" }
                        GradientStop { position: 1.0; color: "#c8d3ba" }
                    }
                    border.color: ThemeValues.color("#00000050")
                    border.width: 1

                    Text {
                        anchors.right: parent.right
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        text: root.display
                        color: "#1b2416"
                        font.pixelSize: 20
                        font.weight: Font.Medium
                        elide: Text.ElideLeft
                        width: parent.width - 14
                        horizontalAlignment: Text.AlignRight
                    }
                }

                Grid {
                    width: parent.width
                    columns: 4
                    columnSpacing: 5
                    rowSpacing: 5

                    readonly property real keyW: (width - 15) / 4
                    readonly property real keyH: 27

                    Repeater {
                        model: [
                            "mc", "m+", "m-", "÷",
                            "7", "8", "9", "×",
                            "4", "5", "6", "−",
                            "1", "2", "3", "+",
                            "c", "0", ".", "="
                        ]

                        Rectangle {
                            required property string modelData
                            width: parent.keyW
                            height: parent.keyH
                            radius: 5
                            readonly property bool isOp: ["÷", "×", "−", "+", "="].includes(modelData)
                            readonly property bool isActiveOp: root.op === modelData
                            gradient: Gradient {
                                GradientStop {
                                    position: 0.0
                                    color: fbMouse.pressed ? "#a8adb5" : (isActiveOp ? "#ffe188" : (isOp ? "#f7f8fa" : "#fcfcfd"))
                                }
                                GradientStop {
                                    position: 1.0
                                    color: fbMouse.pressed ? "#8c9199" : (isActiveOp ? "#f2b844" : (isOp ? "#d8dce2" : "#e3e6eb"))
                                }
                            }
                            border.color: ThemeValues.color("#00000048")
                            border.width: 1

                            Text {
                                anchors.centerIn: parent
                                text: modelData
                                color: "#1c1e22"
                                font.pixelSize: modelData.length > 1 ? 10 : 14
                                font.weight: Font.DemiBold
                            }

                            MouseArea {
                                id: fbMouse
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.press(modelData)
                            }
                        }
                    }
                }
            }
        }
    }
}
