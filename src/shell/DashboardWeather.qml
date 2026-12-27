import QtQuick
import "ThemeValues.js" as ThemeValues

Item {
    id: root
    width: 284
    height: 170

    property var widgetConfig: ({ city: "Cupertino", lat: 37.323, lon: -122.032 })
    property bool useGridBackdrop: false
    property string themeDir: ""
    signal configChanged(var cfg)

    property bool flipped: false
    property string tempText: "--°"
    property string rangeText: ""
    property int currentCode: 2
    property string iconText: "⛅"
    property var forecastDays: []

    readonly property string assetBase: themeDir !== "" ? ("file://" + themeDir + "/images/dashboard/weather/") : ""
    readonly property bool isNight: {
        const h = (new Date()).getHours()
        return h < 6 || h >= 18
    }

    function weatherIcon(code) {
        if (code === 0) return "☀️"
        if (code <= 3) return "⛅"
        if (code <= 48) return "🌫️"
        if (code <= 67) return "🌧️"
        if (code <= 77) return "❄️"
        if (code <= 82) return "🌦️"
        return "⛈️"
    }

    function mainWeatherPng(code) {
        if (code === 0) return "sun.png"
        if (code <= 2) return "partlycloudy.png"
        if (code === 3) return "cloudy.png"
        if (code <= 48) return "fog.png"
        if (code <= 67) return "rain.png"
        if (code <= 77) return "snow.png"
        if (code <= 82) return "rain&sun.png"
        return "lightening.png"
    }

    function miniWeatherPng(code) {
        if (code === 0) return "sun.png"
        if (code <= 2) return "sun-cloud.png"
        if (code === 3) return "clouds.png"
        if (code <= 48) return "fog.png"
        if (code <= 67) return "rain.png"
        if (code <= 77) return "snow.png"
        if (code <= 82) return "sun-rain.png"
        return "lightning.png"
    }

    function dayShort(iso) {
        const parts = iso.split("-")
        if (parts.length !== 3) return ""
        const d = new Date(Number(parts[0]), Number(parts[1]) - 1, Number(parts[2]))
        return Qt.formatDate(d, "ddd").toUpperCase()
    }

    function fetchWeather() {
        const lat = widgetConfig.lat ?? 37.323
        const lon = widgetConfig.lon ?? -122.032
        const xhr = new XMLHttpRequest()
        xhr.onreadystatechange = function() {
            if (xhr.readyState === XMLHttpRequest.DONE && xhr.status === 200) {
                try {
                    const data = JSON.parse(xhr.responseText)
                    const cur = data.current
                    const daily = data.daily
                    if (cur) {
                        tempText = Math.round(cur.temperature_2m) + "°"
                        currentCode = cur.weather_code
                        iconText = weatherIcon(cur.weather_code)
                    }
                    if (daily && daily.temperature_2m_max && daily.temperature_2m_min) {
                        rangeText = "H: " + Math.round(daily.temperature_2m_max[0]) + "°   L: " + Math.round(daily.temperature_2m_min[0]) + "°"
                        const list = []
                        const n = Math.min(6, daily.time.length)
                        for (let i = 0; i < n; i++) {
                            list.push({
                                day: dayShort(daily.time[i]),
                                code: daily.weather_code[i],
                                icon: weatherIcon(daily.weather_code[i]),
                                hi: Math.round(daily.temperature_2m_max[i]) + "°"
                            })
                        }
                        forecastDays = list
                    }
                } catch (e) {}
            }
        }
        xhr.open("GET", "https://api.open-meteo.com/v1/forecast?latitude=" + lat + "&longitude=" + lon
                 + "&current=temperature_2m,weather_code&daily=weather_code,temperature_2m_max,temperature_2m_min&timezone=auto")
        xhr.send()
    }

    function searchCity(name) {
        if (!name || name.trim() === "") return
        const xhr = new XMLHttpRequest()
        xhr.onreadystatechange = function() {
            if (xhr.readyState === XMLHttpRequest.DONE && xhr.status === 200) {
                try {
                    const data = JSON.parse(xhr.responseText)
                    if (data.results && data.results.length > 0) {
                        const hit = data.results[0]
                        root.configChanged({ city: hit.name, lat: hit.latitude, lon: hit.longitude })
                        root.flipped = false
                        Qt.callLater(root.fetchWeather)
                    }
                } catch (e) {}
            }
        }
        xhr.open("GET", "https://geocoding-api.open-meteo.com/v1/search?name=" + encodeURIComponent(name.trim()) + "&count=1")
        xhr.send()
    }

    Timer {
        interval: 1800000
        running: root.visible
        repeat: true
        triggeredOnStart: true
        onTriggered: root.fetchWeather()
    }

    Item {
        anchors.fill: parent

        // Sliced weather widget backdrop (284w)
        Column {
            visible: !root.flipped && weatherTopImg.status === Image.Ready
            anchors.fill: parent
            spacing: 0

            readonly property string mode: root.isNight ? "night" : "day"

            Image {
                id: weatherTopImg
                width: 284; height: 30
                source: root.assetBase !== "" ? root.assetBase + "weather_" + parent.mode + "_top.png" : ""
                asynchronous: false
            }
            Image {
                width: 284; height: root.height - 56
                source: root.assetBase !== "" ? root.assetBase + "weather_" + parent.mode + "_middle.png" : ""
                asynchronous: false
            }
            Image {
                width: 284; height: 26
                source: root.assetBase !== "" ? root.assetBase + "weather_" + parent.mode + "_bottom.png" : ""
                asynchronous: false
            }
        }

        Image {
            id: weatherBackImg
            visible: root.flipped
            anchors.fill: parent
            source: root.assetBase !== "" ? root.assetBase + "weather_backside.png" : ""
            asynchronous: false
        }

        // Fallback card if theme lacks extracted Weather art
        Rectangle {
            visible: (!root.flipped && weatherTopImg.status !== Image.Ready) || (root.flipped && weatherBackImg.status !== Image.Ready)
            anchors.fill: parent
            radius: 12
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#2d60a8" }
                GradientStop { position: 0.55; color: "#1d4177" }
                GradientStop { position: 1.0; color: "#152b4f" }
            }
            border.color: ThemeValues.color("#ffffff40")
            border.width: 1
        }

        // Front: current conditions + 6-day forecast strip
        Item {
            anchors.fill: parent
            visible: !root.flipped

            Text {
                x: 22
                y: 12
                text: widgetConfig.city || "Cupertino"
                color: "#ffffff"
                font.pixelSize: 13
                font.bold: true
            }

            Text {
                x: 22
                y: 30
                text: root.rangeText
                color: ThemeValues.color("#ffffffc8")
                font.pixelSize: 10
            }

            Image {
                id: mainIconImg
                x: 86
                y: -6
                width: 110
                height: 82
                smooth: true
                mipmap: true
                fillMode: Image.PreserveAspectFit
                source: root.assetBase !== "" ? root.assetBase + "Icons/" + root.mainWeatherPng(root.currentCode) : ""
                asynchronous: false
            }
            Text {
                visible: mainIconImg.status !== Image.Ready
                x: 112
                y: 8
                text: root.iconText
                font.pixelSize: 34
            }

            Text {
                anchors.right: parent.right
                anchors.rightMargin: 20
                y: 8
                text: root.tempText
                color: "#ffffff"
                font.pixelSize: 34
                font.weight: Font.Light
            }

            // 6-day forecast band + grid
            Item {
                x: 13
                y: 52
                width: 259
                height: 102

                Image {
                    visible: weatherTopImg.status === Image.Ready
                    x: 1; y: 0; width: 256; height: 21
                    source: root.assetBase !== "" ? root.assetBase + (root.isNight ? "forecast_dayband_night.png" : "forecast_dayband.png") : ""
                    asynchronous: false
                }
                Image {
                    visible: weatherTopImg.status === Image.Ready
                    x: 0; y: 18; width: 259; height: 84
                    source: root.assetBase !== "" ? root.assetBase + "forecast_grid.png" : ""
                    asynchronous: false
                }

                Row {
                    anchors.fill: parent
                    spacing: 0

                    Repeater {
                        model: root.forecastDays
                        Item {
                            required property var modelData
                            width: parent.width / Math.max(1, root.forecastDays.length)
                            height: parent.height

                            Text {
                                y: 4
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: modelData.day
                                color: ThemeValues.color("#ffffffe0")
                                font.pixelSize: 9
                                font.bold: true
                            }
                            Image {
                                id: miniIcon
                                y: 26
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: 32
                                height: 28
                                smooth: true
                                mipmap: true
                                fillMode: Image.PreserveAspectFit
                                source: root.assetBase !== "" ? root.assetBase + "Minis/" + root.miniWeatherPng(modelData.code) : ""
                                asynchronous: false
                            }
                            Text {
                                visible: miniIcon.status !== Image.Ready
                                y: 26
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: modelData.icon
                                font.pixelSize: 15
                            }
                            Text {
                                y: 64
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: modelData.hi
                                color: "#ffffff"
                                font.pixelSize: 10
                                font.bold: true
                            }
                        }
                    }
                }
            }

            Rectangle {
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.rightMargin: 18
                anchors.bottomMargin: 22
                width: 14
                height: 14
                radius: 7
                color: flipHover.containsMouse ? ThemeValues.color("#ffffff35") : "transparent"

                Text {
                    anchors.centerIn: parent
                    text: "i"
                    color: ThemeValues.color("#ffffffcc")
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

        // Back: city search
        Column {
            visible: root.flipped
            anchors.centerIn: parent
            width: parent.width - 40
            spacing: 10

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "Enter City Name"
                color: "#ffffff"
                font.pixelSize: 12
                font.bold: true
            }

            Rectangle {
                width: parent.width
                height: 28
                radius: 6
                color: ThemeValues.color("#00000040")
                border.color: ThemeValues.color("#ffffff50")
                border.width: 1

                TextInput {
                    id: cityInput
                    anchors.fill: parent
                    anchors.margins: 6
                    verticalAlignment: TextInput.AlignVCenter
                    color: "#ffffff"
                    font.pixelSize: 12
                    text: widgetConfig.city || "Cupertino"
                    onAccepted: root.searchCity(text)
                }
            }

            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 10

                Rectangle {
                    width: 66
                    height: 24
                    radius: 5
                    color: ThemeValues.color("#ffffff28")
                    Text { anchors.centerIn: parent; text: "Cancel"; color: "#ffffff"; font.pixelSize: 11 }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.flipped = false }
                }
                Rectangle {
                    width: 66
                    height: 24
                    radius: 5
                    color: "#0a84ff"
                    Text { anchors.centerIn: parent; text: "Done"; color: "#ffffff"; font.pixelSize: 11; font.bold: true }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.searchCity(cityInput.text) }
                }
            }
        }
    }
}
