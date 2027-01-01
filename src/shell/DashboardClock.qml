import QtQuick
import "ThemeValues.js" as ThemeValues

Item {
    id: root
    width: 172
    height: 172

    property var widgetConfig: ({ tzOffset: 0, city: "Local" })
    property bool useGridBackdrop: false
    property string themeDir: ""
    signal configChanged(var cfg)

    property bool flipped: false
    property date now: new Date()

    readonly property string assetBase: themeDir !== "" ? ("file://" + themeDir + "/images/dashboard/clock/") : ""

    readonly property var cities: [
        { city: "Local", tzOffset: 0, local: true },
        { city: "Cupertino", tzOffset: -8, local: false },
        { city: "New York", tzOffset: -5, local: false },
        { city: "London", tzOffset: 0, local: false },
        { city: "Paris", tzOffset: 1, local: false },
        { city: "Yerevan", tzOffset: 4, local: false },
        { city: "Tokyo", tzOffset: 9, local: false }
    ]

    function cityDate() {
        const d = root.now
        if (widgetConfig.city === "Local" || widgetConfig.city === undefined) {
            return d
        }
        const utcMs = d.getTime() + d.getTimezoneOffset() * 60000
        return new Date(utcMs + (widgetConfig.tzOffset ?? 0) * 3600000)
    }

    Timer {
        interval: 1000
        running: root.visible
        repeat: true
        triggeredOnStart: true
        onTriggered: {
            root.now = new Date()
            face.requestPaint()
        }
    }

    Item {
        anchors.fill: parent

        Image {
            id: pmbaseImg
            visible: !root.flipped
            anchors.fill: parent
            source: root.assetBase !== "" ? root.assetBase + "pmbase.png" : ""
            asynchronous: false
        }
        Image {
            id: bkclockImg
            visible: root.flipped
            anchors.fill: parent
            source: root.assetBase !== "" ? root.assetBase + "bkclock.png" : ""
            asynchronous: false
        }

        // Fallback housing if theme lacks extracted clock art
        Rectangle {
            visible: (!root.flipped && pmbaseImg.status !== Image.Ready) || (root.flipped && bkclockImg.status !== Image.Ready)
            anchors.fill: parent
            radius: 12
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#323438" }
                GradientStop { position: 0.45; color: "#191a1d" }
                GradientStop { position: 1.0; color: "#0b0b0d" }
            }
            border.color: ThemeValues.color("#ffffff35")
            border.width: 1
        }

        Item {
            anchors.fill: parent
            visible: !root.flipped

            Text {
                y: 14
                anchors.horizontalCenter: parent.horizontalCenter
                text: root.cityDate().getHours() >= 12 ? "PM" : "AM"
                color: "#d1d5db"
                font.pixelSize: 8
                font.bold: true
            }

            Canvas {
                id: face
                x: 30
                y: 26
                width: 112
                height: 112

                onPaint: {
                    const ctx = getContext("2d")
                    const w = width, h = height, r = w / 2 - 2
                    const cx = w / 2, cy = h / 2
                    ctx.clearRect(0, 0, w, h)

                    const d = root.cityDate()
                    const hr = d.getHours()
                    const isNight = hr < 6 || hr >= 18

                    ctx.beginPath()
                    ctx.arc(cx, cy, r, 0, Math.PI * 2)
                    ctx.fillStyle = isNight ? "#1a1b1f" : "#f5f5f7"
                    ctx.fill()
                    ctx.lineWidth = 2
                    ctx.strokeStyle = "#8e8e93"
                    ctx.stroke()

                    ctx.font = "bold 10px sans-serif"
                    ctx.textAlign = "center"
                    ctx.textBaseline = "middle"
                    ctx.fillStyle = isNight ? "#f2f2f7" : "#1d1d1f"
                    for (let i = 1; i <= 12; i++) {
                        const a = (i * Math.PI) / 6
                        const nr = r - 12
                        ctx.fillText(String(i), cx + Math.sin(a) * nr, cy - Math.cos(a) * nr)
                    }

                    const sec = d.getSeconds()
                    const min = d.getMinutes() + sec / 60
                    const hour = (hr % 12) + min / 60

                    const ha = (hour * Math.PI) / 6
                    ctx.beginPath()
                    ctx.moveTo(cx, cy)
                    ctx.lineTo(cx + Math.sin(ha) * (r * 0.48), cy - Math.cos(ha) * (r * 0.48))
                    ctx.lineWidth = 3.2
                    ctx.lineCap = "round"
                    ctx.strokeStyle = isNight ? "#ffffff" : "#1d1d1f"
                    ctx.stroke()

                    const ma = (min * Math.PI) / 30
                    ctx.beginPath()
                    ctx.moveTo(cx, cy)
                    ctx.lineTo(cx + Math.sin(ma) * (r * 0.72), cy - Math.cos(ma) * (r * 0.72))
                    ctx.lineWidth = 2.2
                    ctx.lineCap = "round"
                    ctx.strokeStyle = isNight ? "#ffffff" : "#1d1d1f"
                    ctx.stroke()

                    const sa = (sec * Math.PI) / 30
                    ctx.beginPath()
                    ctx.moveTo(cx, cy)
                    ctx.lineTo(cx + Math.sin(sa) * (r * 0.8), cy - Math.cos(sa) * (r * 0.8))
                    ctx.lineWidth = 1.2
                    ctx.strokeStyle = "#ff3b30"
                    ctx.stroke()

                    ctx.beginPath()
                    ctx.arc(cx, cy, 3, 0, Math.PI * 2)
                    ctx.fillStyle = "#ff3b30"
                    ctx.fill()
                }
            }

            Text {
                x: 31
                y: 140
                width: 111
                horizontalAlignment: Text.AlignHCenter
                text: (widgetConfig.city || "Local").toUpperCase()
                color: "#f2f2f7"
                font.pixelSize: 9
                font.bold: true
                font.letterSpacing: 0.7
            }

            Rectangle {
                x: 142
                y: 140
                width: 15
                height: 15
                radius: 7.5
                color: flipHover.containsMouse ? ThemeValues.color("#ffffff35") : "transparent"

                Text {
                    anchors.centerIn: parent
                    text: "i"
                    color: "#d1d5db"
                    font.pixelSize: 10
                    font.italic: true
                    font.bold: true
                }

                MouseArea {
                    id: flipHover
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.flipped = true
                }
            }
        }

        Column {
            visible: root.flipped
            anchors.centerIn: parent
            spacing: 4

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "City"
                color: "#9ca3af"
                font.pixelSize: 10
                font.bold: true
            }

            Repeater {
                model: root.cities
                Rectangle {
                    required property var modelData
                    width: 120
                    height: 17
                    radius: 4
                    color: (widgetConfig.city || "Local") === modelData.city ? "#0a84ff" : (cityMouse.containsMouse ? ThemeValues.color("#ffffff18") : "transparent")
                    Text {
                        anchors.centerIn: parent
                        text: modelData.city
                        color: "#ffffff"
                        font.pixelSize: 10
                    }
                    MouseArea {
                        id: cityMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            root.configChanged({ city: modelData.city, tzOffset: modelData.tzOffset })
                            root.flipped = false
                            face.requestPaint()
                        }
                    }
                }
            }
        }
    }
}
