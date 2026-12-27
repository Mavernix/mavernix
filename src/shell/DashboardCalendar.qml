import QtQuick
import "ThemeValues.js" as ThemeValues

Item {
    id: root
    width: 326
    height: 163

    property var widgetConfig: ({})
    property bool useGridBackdrop: false
    property string themeDir: ""
    signal configChanged(var cfg)

    property date today: new Date()
    property int shownYear: today.getFullYear()
    property int shownMonth: today.getMonth()

    readonly property string assetBase: themeDir !== "" ? ("file://" + themeDir + "/images/dashboard/calendar/") : ""

    function monthDays() {
        const first = new Date(shownYear, shownMonth, 1)
        const startPad = first.getDay()
        const count = new Date(shownYear, shownMonth + 1, 0).getDate()
        const cells = []
        for (let i = 0; i < startPad; i++) cells.push(0)
        for (let d = 1; d <= count; d++) cells.push(d)
        while (cells.length % 7 !== 0) cells.push(0)
        return cells
    }

    // Calendar widget background (320x162)
    Item {
        anchors.fill: parent

        Image {
            id: bgLeft
            x: 0; y: 0; width: 12; height: 162
            source: root.assetBase !== "" ? root.assetBase + "background_left.png" : ""
            asynchronous: false
        }
        Image {
            x: 12; y: 0; width: root.width - 24; height: 163
            source: root.assetBase !== "" ? root.assetBase + "background_middle.png" : ""
            asynchronous: false
        }
        Image {
            x: root.width - 12; y: 0; width: 12; height: 162
            source: root.assetBase !== "" ? root.assetBase + "background_right.png" : ""
            asynchronous: false
        }

        // Fallback frame if theme lacks extracted art
        Rectangle {
            visible: bgLeft.status !== Image.Ready
            anchors.fill: parent
            radius: 10
            color: "#e6e8ec"
            border.color: ThemeValues.color("#00000044")
            border.width: 1
        }

        // Left half: daycard (148x147)
        Item {
            x: 6
            y: 3
            width: 148
            height: 147

            Image {
                id: dayCardImg
                anchors.fill: parent
                source: root.assetBase !== "" ? root.assetBase + "daycard.png" : ""
                asynchronous: false
            }
            Rectangle {
                visible: dayCardImg.status !== Image.Ready
                anchors.fill: parent
                radius: 7
                gradient: Gradient {
                    GradientStop { position: 0.0; color: "#2c2e32" }
                    GradientStop { position: 0.49; color: "#141517" }
                    GradientStop { position: 0.51; color: "#1c1d20" }
                    GradientStop { position: 1.0; color: "#0b0b0c" }
                }
            }

            Text {
                anchors.top: parent.top
                anchors.topMargin: 12
                anchors.horizontalCenter: parent.horizontalCenter
                text: Qt.formatDate(root.today, "dddd")
                color: "#a8e61d"
                font.pixelSize: 16
                font.bold: true
            }

            Image {
                x: 3
                y: 83
                width: 142
                height: 3
                visible: dayCardImg.status === Image.Ready
                source: root.assetBase !== "" ? root.assetBase + "divider_line.png" : ""
                asynchronous: false
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 8
                text: String(root.today.getDate())
                color: "#ffffff"
                font.pixelSize: 80
                font.bold: true
                lineHeight: 0.9
            }
        }

        // Right half: monthcard (166x147)
        Item {
            x: 154
            y: 3
            width: 166
            height: 147

            Image {
                id: monthCardImg
                anchors.fill: parent
                source: root.assetBase !== "" ? root.assetBase + "monthcard.png" : ""
                asynchronous: false
            }
            Rectangle {
                visible: monthCardImg.status !== Image.Ready
                anchors.fill: parent
                radius: 7
                gradient: Gradient {
                    GradientStop { position: 0.0; color: "#2c2e32" }
                    GradientStop { position: 1.0; color: "#0e0f11" }
                }
            }

            Item {
                width: parent.width
                height: 24
                y: 6

                Image {
                    x: 12
                    anchors.verticalCenter: parent.verticalCenter
                    width: 6
                    height: 10
                    source: root.assetBase !== "" ? root.assetBase + (prevMouse.pressed ? "bar_left_pressed.png" : "bar_left.png") : ""
                    asynchronous: false
                    MouseArea {
                        id: prevMouse
                        anchors.fill: parent
                        anchors.margins: -6
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (root.shownMonth === 0) { root.shownMonth = 11; root.shownYear -= 1 }
                            else { root.shownMonth -= 1 }
                        }
                    }
                }

                Text {
                    anchors.centerIn: parent
                    text: Qt.formatDate(new Date(root.shownYear, root.shownMonth, 1), "MMMM yyyy")
                    color: "#a8e61d"
                    font.pixelSize: 11
                    font.bold: true
                }

                Image {
                    x: parent.width - 18
                    anchors.verticalCenter: parent.verticalCenter
                    width: 6
                    height: 10
                    source: root.assetBase !== "" ? root.assetBase + (nextMouse.pressed ? "bar_right_pressed.png" : "bar_right.png") : ""
                    asynchronous: false
                    MouseArea {
                        id: nextMouse
                        anchors.fill: parent
                        anchors.margins: -6
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (root.shownMonth === 11) { root.shownMonth = 0; root.shownYear += 1 }
                            else { root.shownMonth += 1 }
                        }
                    }
                }
            }

            Row {
                x: 8
                y: 30
                width: parent.width - 16
                Repeater {
                    model: ["S", "M", "T", "W", "T", "F", "S"]
                    Text {
                        required property string modelData
                        width: (parent.width) / 7
                        horizontalAlignment: Text.AlignHCenter
                        text: modelData
                        color: "#9ca3af"
                        font.pixelSize: 9
                        font.bold: true
                    }
                }
            }

            Grid {
                x: 8
                y: 44
                width: parent.width - 16
                columns: 7
                rowSpacing: 2

                Repeater {
                    model: root.monthDays()
                    Text {
                        required property int modelData
                        width: (parent.width) / 7
                        height: 15
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        text: modelData > 0 ? String(modelData) : ""
                        readonly property bool isToday: modelData === root.today.getDate()
                            && root.shownMonth === root.today.getMonth()
                            && root.shownYear === root.today.getFullYear()
                        color: isToday ? "#a8e61d" : "#f2f2f7"
                        font.pixelSize: 10
                        font.bold: isToday
                    }
                }
            }
        }
    }
}
