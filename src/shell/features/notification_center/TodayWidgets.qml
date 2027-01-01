// The Today page of the Notification Center's "today" variant: a Do Not
// Disturb switch, and small tools the user picks and orders with Edit
// (a calendar, a calculator, a world clock). Which ones is kept under
// [notifications] today_widgets.
//
// From Darwinism (github.com/Davit-2100/Darwinism, NotificationToday.qml).

import QtQuick
import Quickshell
import qs
import "../../ThemeValues.js" as ThemeValues

Item {
    id: today

    required property var list
    required property var banners
    required property var choices
    required property bool isDark

    // Made from the list's own text colour, so they fit any theme.
    readonly property color fgPrimary: list.textColor
    readonly property color fgSecondary: Qt.alpha(fgPrimary, 0.6)
    readonly property color dividerColor: Qt.alpha(fgPrimary, 0.11)
    readonly property color sectionBg: Qt.alpha(fgPrimary, 0.05)
    readonly property color cardBg: list.cardColor
    readonly property color cardBorder: list.cardBorderColor
    readonly property string fontFamily: list.theme.fonts.notification_list.family
    readonly property bool roundedCards: list.cards

    property bool editing: false
    readonly property var chosenWidgets: choices.value("notifications", "today_widgets")
    readonly property var activeWidgets: Array.isArray(chosenWidgets)
        ? chosenWidgets.filter(id => allWidgetMeta.some(widget => widget.id === id))
        : ["calendar", "calculator", "clock"]
    readonly property var allWidgetMeta: [
        { id: "calendar", title: "Calendar" },
        { id: "calculator", title: "Calculator" },
        { id: "clock", title: "World Clock" }
    ]

    function saveWidgets(widgets) {
        choices.set("notifications", "today_widgets", widgets)
    }

    function moveWidget(index, delta) {
        const target = index + delta
        if (target < 0 || target >= activeWidgets.length) return
        const copy = activeWidgets.slice()
        const tmp = copy[index]
        copy[index] = copy[target]
        copy[target] = tmp
        saveWidgets(copy)
    }

    function removeWidget(id) {
        saveWidgets(activeWidgets.filter(w => w !== id))
    }

    function addWidget(id) {
        if (!activeWidgets.includes(id)) {
            saveWidgets(activeWidgets.concat([id]))
        }
    }

    function widgetTitle(id) {
        const hit = allWidgetMeta.find(m => m.id === id)
        return hit ? hit.title : id
    }

    property date now: new Date()
    Timer {
        interval: 1000
        running: today.visible
        repeat: true
        triggeredOnStart: true
        onTriggered: today.now = new Date()
    }

    function ordinalSuffix(day) {
        if (day >= 11 && day <= 13) return "th"
        switch (day % 10) {
        case 1: return "st"
        case 2: return "nd"
        case 3: return "rd"
        default: return "th"
        }
    }

    Flickable {
        anchors.top: parent.top
        anchors.bottom: footerBar.top
        anchors.left: parent.left
        anchors.right: parent.right
        contentWidth: width
        contentHeight: contentCol.height + 20
        clip: true

        TrackpadScroll {}

        Column {
            id: contentCol
            width: parent.width
            spacing: today.roundedCards ? 10 : 0

            // --- Do Not Disturb ---------------------------------------------
            Item {
                width: parent.width
                height: 54

                Row {
                    anchors.left: parent.left
                    anchors.leftMargin: 18
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 10

                    Item {
                        width: 16
                        height: 16
                        anchors.verticalCenter: parent.verticalCenter

                        Image {
                            id: dndMoonImg
                            anchors.centerIn: parent
                            width: 14
                            height: 14
                            source: today.list.themeDirectory !== ""
                                ? ("file://" + today.list.themeDirectory + "/images/notifications/dnd-moon.png")
                                : ""
                            asynchronous: false
                        }

                        Canvas {
                            visible: dndMoonImg.status !== Image.Ready
                            anchors.centerIn: parent
                            width: 14
                            height: 14
                            property color moonColor: Qt.alpha(today.fgPrimary, 0.85)
                            onMoonColorChanged: requestPaint()
                            onPaint: {
                                const ctx = getContext("2d")
                                ctx.clearRect(0, 0, width, height)
                                ctx.save()
                                ctx.fillStyle = moonColor
                                ctx.beginPath()
                                ctx.arc(7.2, 7.0, 5.6, 0, Math.PI * 2)
                                ctx.fill()
                                ctx.globalCompositeOperation = "destination-out"
                                ctx.beginPath()
                                ctx.arc(9.8, 5.1, 4.7, 0, Math.PI * 2)
                                ctx.fill()
                                ctx.restore()
                            }
                        }
                    }

                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        Text {
                            text: today.list.settings.config.notifications?.do_not_disturb_label ?? "Do Not Disturb"
                            color: today.fgPrimary
                            font.family: today.fontFamily
                            font.pixelSize: 13
                            font.weight: Font.Medium
                        }
                        Text {
                            text: today.banners.doNotDisturb ? "Notifications silenced" : "Alerts enabled"
                            color: today.fgSecondary
                            font.family: today.fontFamily
                            font.pixelSize: 11
                        }
                    }
                }

                Item {
                    id: dndSpriteSwitch
                    anchors.right: parent.right
                    anchors.rightMargin: 18
                    anchors.verticalCenter: parent.verticalCenter
                    width: switchTrackImg.status === Image.Ready ? 57 : 58
                    height: switchTrackImg.status === Image.Ready ? 21 : 22

                    Image {
                        id: switchTrackImg
                        anchors.fill: parent
                        source: today.list.themeDirectory !== ""
                            ? ("file://" + today.list.themeDirectory + "/images/notifications/"
                               + (today.banners.doNotDisturb ? "switch-on.png" : "switch-off.png"))
                            : ""
                        asynchronous: false
                    }

                    Rectangle {
                        visible: switchTrackImg.status !== Image.Ready
                        anchors.fill: parent
                        radius: height / 2
                        color: today.banners.doNotDisturb
                            ? "#007aff"
                            : ThemeValues.color(today.isDark ? "#ffffff24" : "#0000001f")
                        border.color: ThemeValues.color(today.isDark ? "#ffffff26" : "#00000022")
                        border.width: 1
                    }

                    Text {
                        visible: today.banners.doNotDisturb
                        anchors.left: parent.left
                        anchors.leftMargin: 9
                        anchors.verticalCenter: parent.verticalCenter
                        text: "ON"
                        color: "#ffffff"
                        font.family: today.fontFamily
                        font.pixelSize: 10
                        font.bold: true
                    }

                    Text {
                        visible: !today.banners.doNotDisturb
                        anchors.right: parent.right
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        text: "OFF"
                        color: today.fgSecondary
                        font.family: today.fontFamily
                        font.pixelSize: 10
                        font.bold: true
                    }

                    Image {
                        visible: switchTrackImg.status === Image.Ready
                        x: today.banners.doNotDisturb ? parent.width - width : 0
                        y: 0
                        width: 20
                        height: 21
                        source: today.list.themeDirectory !== ""
                            ? ("file://" + today.list.themeDirectory + "/images/notifications/"
                               + (dndSpriteMouse.pressed ? "switch-knob-pressed.png" : "switch-knob.png"))
                            : ""
                        asynchronous: false
                        Behavior on x { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                    }

                    Rectangle {
                        visible: switchTrackImg.status !== Image.Ready
                        x: today.banners.doNotDisturb ? parent.width - width - 2 : 2
                        anchors.verticalCenter: parent.verticalCenter
                        width: 18
                        height: 18
                        radius: 9
                        color: "#ffffff"
                        border.color: ThemeValues.color("#00000028")
                        border.width: 1
                        Behavior on x { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                    }

                    MouseArea {
                        id: dndSpriteMouse
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: today.banners.doNotDisturb = !today.banners.doNotDisturb
                    }
                }

                Rectangle {
                    visible: !today.roundedCards
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: 1
                    color: today.dividerColor
                }
            }

            // --- Active Today Widgets -----------------------------------------
            Repeater {
                model: today.activeWidgets

                Item {
                    id: widgetCard
                    required property string modelData
                    required property int index
                    width: contentCol.width
                    height: cardInner.height

                    Rectangle {
                        visible: today.roundedCards
                        anchors.fill: cardInner
                        radius: 10
                        color: today.cardBg
                        border.color: today.cardBorder
                        border.width: 1
                    }

                    Column {
                        id: cardInner
                        x: today.roundedCards ? 12 : 0
                        width: contentCol.width - (today.roundedCards ? 24 : 0)

                        // Section header (with Edit controls when today.editing)
                        Rectangle {
                            width: parent.width
                            height: 26
                            color: today.roundedCards ? "transparent" : today.sectionBg

                            Text {
                                anchors.left: parent.left
                                anchors.leftMargin: 14
                                anchors.verticalCenter: parent.verticalCenter
                                text: today.widgetTitle(widgetCard.modelData)
                                color: today.fgSecondary
                                font.family: today.fontFamily
                                font.pixelSize: 12
                                font.weight: Font.Medium
                            }

                            Row {
                                visible: today.editing
                                anchors.right: parent.right
                                anchors.rightMargin: 10
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 6

                                Rectangle {
                                    width: 20; height: 20; radius: 4
                                    color: ThemeValues.color(today.isDark ? "#ffffff20" : "#00000014")
                                    opacity: widgetCard.index > 0 ? 1 : 0.35
                                    Text { anchors.centerIn: parent; text: "↑"; color: today.fgPrimary; font.pixelSize: 11 }
                                    MouseArea {
                                        anchors.fill: parent
                                        onClicked: today.moveWidget(widgetCard.index, -1)
                                    }
                                }
                                Rectangle {
                                    width: 20; height: 20; radius: 4
                                    color: ThemeValues.color(today.isDark ? "#ffffff20" : "#00000014")
                                    opacity: widgetCard.index < today.activeWidgets.length - 1 ? 1 : 0.35
                                    Text { anchors.centerIn: parent; text: "↓"; color: today.fgPrimary; font.pixelSize: 11 }
                                    MouseArea {
                                        anchors.fill: parent
                                        onClicked: today.moveWidget(widgetCard.index, 1)
                                    }
                                }
                                Rectangle {
                                    width: 20; height: 20; radius: 10
                                    color: "#ff3b30"
                                    Text { anchors.centerIn: parent; text: "−"; color: "#ffffff"; font.pixelSize: 13; font.bold: true }
                                    MouseArea {
                                        anchors.fill: parent
                                        onClicked: today.removeWidget(widgetCard.modelData)
                                    }
                                }
                            }
                        }

                        // Widget body
                        Loader {
                            width: parent.width
                            sourceComponent: {
                                switch (widgetCard.modelData) {
                                case "calendar": return calendarComp
                                case "calculator": return calculatorComp
                                case "clock": return clockComp
                                default: return null
                                }
                            }
                        }

                        Rectangle {
                            visible: !today.roundedCards
                            width: parent.width
                            height: 1
                            color: today.dividerColor
                        }
                    }
                }
            }

            // --- Edit Mode: Available widgets to add --------------------------
            Column {
                visible: today.editing
                width: parent.width
                spacing: 6

                Text {
                    x: 18
                    text: "Available Widgets"
                    color: today.fgSecondary
                    font.family: today.fontFamily
                    font.pixelSize: 11
                    font.bold: true
                }

                Repeater {
                    model: today.allWidgetMeta.filter(m => !today.activeWidgets.includes(m.id))

                    Item {
                        required property var modelData
                        width: contentCol.width
                        height: 36

                        Row {
                            anchors.left: parent.left
                            anchors.leftMargin: 18
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 10

                            Rectangle {
                                width: 20; height: 20; radius: 10
                                color: "#34c759"
                                Text { anchors.centerIn: parent; text: "+"; color: "#ffffff"; font.pixelSize: 14; font.bold: true }
                            }
                            Text {
                                text: modelData.title
                                color: today.fgPrimary
                                font.family: today.fontFamily
                                font.pixelSize: 13
                                anchors.verticalCenter: parent.verticalCenter
                            }
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: today.addWidget(modelData.id)
                        }
                    }
                }
            }
        }
    }

    // --- Bottom Edit / Done bar -----------------------------------------------
    Item {
        id: footerBar
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        height: 44

        Rectangle {
            anchors.top: parent.top
            width: parent.width
            height: 1
            color: today.dividerColor
        }

        Rectangle {
            anchors.centerIn: parent
            width: 84
            height: 24
            radius: 5
            color: editMouse.containsMouse
                ? ThemeValues.color(today.isDark ? "#ffffff2e" : "#0000001e")
                : ThemeValues.color(today.isDark ? "#ffffff1a" : "#00000012")
            border.color: today.cardBorder
            border.width: 1

            Text {
                anchors.centerIn: parent
                text: today.editing ? "Done" : "Edit"
                color: today.fgPrimary
                font.family: today.fontFamily
                font.pixelSize: 12
                font.weight: Font.Medium
            }

            MouseArea {
                id: editMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: today.editing = !today.editing
            }
        }
    }

    // --- Widget Components ----------------------------------------------------

    Component {
        id: calendarComp
        Item {
            id: calRoot
            width: parent ? parent.width : 336
            height: calCol.height + 20

            property int shownYear: today.now.getFullYear()
            property int shownMonth: today.now.getMonth()

            function monthDays() {
                const first = new Date(shownYear, shownMonth, 1)
                const pad = first.getDay()
                const count = new Date(shownYear, shownMonth + 1, 0).getDate()
                const cells = []
                for (let i = 0; i < pad; i++) cells.push(0)
                for (let d = 1; d <= count; d++) cells.push(d)
                while (cells.length % 7 !== 0) cells.push(0)
                return cells
            }

            Column {
                id: calCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.topMargin: 8
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                spacing: 10

                Text {
                    width: parent.width
                    text: Qt.formatDate(today.now, "dddd") + ",\n"
                          + Qt.formatDate(today.now, "MMMM d") + today.ordinalSuffix(today.now.getDate())
                    color: today.fgPrimary
                    font.family: today.fontFamily
                    font.pixelSize: 24
                    font.weight: Font.Light
                    lineHeight: 1.15
                }

                Column {
                    width: parent.width
                    spacing: 4

                    Item {
                        width: parent.width
                        height: 20

                        Text {
                            anchors.left: parent.left
                            anchors.verticalCenter: parent.verticalCenter
                            text: Qt.formatDate(new Date(calRoot.shownYear, calRoot.shownMonth, 1), "MMMM yyyy")
                            color: today.fgPrimary
                            font.family: today.fontFamily
                            font.pixelSize: 12
                            font.bold: true
                        }

                        Row {
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 12

                            Text {
                                text: "‹"
                                color: today.fgSecondary
                                font.pixelSize: 16
                                MouseArea {
                                    anchors.fill: parent; anchors.margins: -4
                                    onClicked: {
                                        if (calRoot.shownMonth === 0) { calRoot.shownMonth = 11; calRoot.shownYear -= 1 }
                                        else calRoot.shownMonth -= 1
                                    }
                                }
                            }
                            Text {
                                text: "›"
                                color: today.fgSecondary
                                font.pixelSize: 16
                                MouseArea {
                                    anchors.fill: parent; anchors.margins: -4
                                    onClicked: {
                                        if (calRoot.shownMonth === 11) { calRoot.shownMonth = 0; calRoot.shownYear += 1 }
                                        else calRoot.shownMonth += 1
                                    }
                                }
                            }
                        }
                    }

                    Row {
                        width: parent.width
                        Repeater {
                            model: ["Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"]
                            Text {
                                required property string modelData
                                width: parent.width / 7
                                horizontalAlignment: Text.AlignHCenter
                                text: modelData
                                color: today.fgSecondary
                                font.family: today.fontFamily
                                font.pixelSize: 10
                                font.bold: true
                            }
                        }
                    }

                    Grid {
                        columns: 7
                        width: parent.width
                        rowSpacing: 2

                        Repeater {
                            model: calRoot.monthDays()
                            Item {
                                required property int modelData
                                readonly property bool isToday:
                                    modelData > 0
                                    && modelData === today.now.getDate()
                                    && calRoot.shownMonth === today.now.getMonth()
                                    && calRoot.shownYear === today.now.getFullYear()
                                width: parent.width / 7
                                height: 21

                                Rectangle {
                                    visible: isToday
                                    anchors.centerIn: parent
                                    width: 19; height: 19; radius: 10
                                    color: "#ff3b30"
                                }
                                Text {
                                    anchors.centerIn: parent
                                    text: modelData > 0 ? String(modelData) : ""
                                    color: isToday ? "#ffffff" : today.fgPrimary
                                    font.family: today.fontFamily
                                    font.pixelSize: 11
                                    font.bold: isToday
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    Component {
        id: calculatorComp
        Item {
            id: calcRoot
            width: parent ? parent.width : 336
            height: calcCol.height + 20

            property string display: "0"
            property double stored: 0
            property string op: ""
            property bool clearNext: false

            function press(key) {
                if (key >= "0" && key <= "9") {
                    if (clearNext || display === "0") { display = key; clearNext = false }
                    else if (display.length < 12) display += key
                    return
                }
                if (key === ".") {
                    if (clearNext) { display = "0."; clearNext = false }
                    else if (!display.includes(".")) display += "."
                    return
                }
                if (key === "C") { display = "0"; stored = 0; op = ""; clearNext = false; return }
                if (key === "+/-") { const v = parseFloat(display); if (!isNaN(v) && v !== 0) display = String(-v); return }
                if (key === "%") { const v = parseFloat(display); if (!isNaN(v)) display = String(v / 100); return }
                if (key === "=") { compute(); op = ""; clearNext = true; return }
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

            Column {
                id: calcCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.topMargin: 6
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                spacing: 6

                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignRight
                    text: calcRoot.display
                    color: today.fgPrimary
                    font.family: today.fontFamily
                    font.pixelSize: 26
                    font.weight: Font.Light
                    elide: Text.ElideLeft
                }

                Column {
                    width: parent.width
                    spacing: 1

                    Repeater {
                        model: [
                            ["C", "+/-", "%", "÷"],
                            ["7", "8", "9", "×"],
                            ["4", "5", "6", "−"],
                            ["1", "2", "3", "+"],
                            ["0", ".", "="]
                        ]

                        Row {
                            required property var modelData
                            width: parent.width
                            spacing: 1

                            Repeater {
                                model: modelData
                                Rectangle {
                                    required property string modelData
                                    readonly property bool isOp: ["÷", "×", "−", "+", "="].includes(modelData)
                                    readonly property bool isWide: modelData === "0"
                                    width: isWide ? (calcCol.width - 3) / 2 + 1 : (calcCol.width - 3) / 4
                                    height: 34
                                    color: calcKeyMouse.pressed
                                        ? (isOp ? "#cc7a00" : ThemeValues.color(today.isDark ? "#ffffff40" : "#00000030"))
                                        : (isOp ? "#ff9f0a" : ThemeValues.color(today.isDark ? "#ffffff24" : "#00000018"))

                                    Text {
                                        anchors.centerIn: parent
                                        text: modelData
                                        color: isOp ? "#ffffff" : today.fgPrimary
                                        font.family: today.fontFamily
                                        font.pixelSize: 14
                                    }
                                    MouseArea {
                                        id: calcKeyMouse
                                        anchors.fill: parent
                                        onClicked: calcRoot.press(modelData)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    Component {
        id: clockComp
        Item {
            id: clockRoot
            width: parent ? parent.width : 336
            height: 108

            property int cityIndex: 0
            readonly property var cities: [
                { name: "Local", offset: 0, local: true, summer: "" },
                { name: "Cupertino", offset: -8, local: false, summer: "us" },
                { name: "New York", offset: -5, local: false, summer: "us" },
                { name: "London", offset: 0, local: false, summer: "eu" },
                { name: "Yerevan", offset: 4, local: false, summer: "" },
                { name: "Tokyo", offset: 9, local: false, summer: "" }
            ]

            // The nth Sunday of a month (0 the first, -1 the last) at an hour UTC.
            function sunday(year, month, nth, hour) {
                const day = nth >= 0
                    ? 1 + (7 - new Date(Date.UTC(year, month, 1)).getUTCDay()) % 7 + 7 * nth
                    : new Date(Date.UTC(year, month + 1, 0)).getUTCDate()
                      - new Date(Date.UTC(year, month + 1, 0)).getUTCDay()
                return Date.UTC(year, month, day, hour)
            }
            // Summer time: by the rules of the United States or of Europe.
            function isSummer(city) {
                const now = today.now.getTime()
                const year = today.now.getUTCFullYear()
                if (city.summer === "us") {
                    return now >= sunday(year, 2, 1, 2 - city.offset) && now < sunday(year, 10, 0, 1 - city.offset)
                }
                return city.summer === "eu" && now >= sunday(year, 2, -1, 1) && now < sunday(year, 9, -1, 1)
            }

            function cityTime() {
                const c = cities[cityIndex]
                if (c.local) return today.now
                const utcMs = today.now.getTime() + today.now.getTimezoneOffset() * 60000
                return new Date(utcMs + (c.offset + (isSummer(c) ? 1 : 0)) * 3600000)
            }

            Connections {
                target: today
                function onNowChanged() { clockFace.requestPaint() }
            }

            Column {
                anchors.left: parent.left
                anchors.leftMargin: 20
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4

                Canvas {
                    id: clockFace
                    width: 64
                    height: 64
                    anchors.horizontalCenter: parent.horizontalCenter

                    onPaint: {
                        const ctx = getContext("2d")
                        const w = width, h = height, r = w / 2 - 2
                        const cx = w / 2, cy = h / 2
                        ctx.clearRect(0, 0, w, h)

                        const d = clockRoot.cityTime()
                        const hr = d.getHours()
                        const isNight = hr < 6 || hr >= 18

                        ctx.beginPath()
                        ctx.arc(cx, cy, r, 0, Math.PI * 2)
                        ctx.fillStyle = isNight ? "#1b1c20" : "#f5f5f7"
                        ctx.fill()
                        ctx.lineWidth = 2
                        ctx.strokeStyle = "#8e8e93"
                        ctx.stroke()

                        for (let i = 0; i < 12; i++) {
                            const a = (i * Math.PI) / 6
                            const inner = i % 3 === 0 ? r - 6 : r - 4
                            ctx.beginPath()
                            ctx.moveTo(cx + Math.sin(a) * inner, cy - Math.cos(a) * inner)
                            ctx.lineTo(cx + Math.sin(a) * (r - 2), cy - Math.cos(a) * (r - 2))
                            ctx.lineWidth = 1
                            ctx.strokeStyle = isNight ? "#e5e5ea" : "#1d1d1f"
                            ctx.stroke()
                        }

                        const sec = d.getSeconds()
                        const min = d.getMinutes() + sec / 60
                        const hour = (hr % 12) + min / 60

                        const ha = (hour * Math.PI) / 6
                        ctx.beginPath()
                        ctx.moveTo(cx, cy)
                        ctx.lineTo(cx + Math.sin(ha) * (r * 0.5), cy - Math.cos(ha) * (r * 0.5))
                        ctx.lineWidth = 2.2
                        ctx.lineCap = "round"
                        ctx.strokeStyle = isNight ? "#ffffff" : "#1d1d1f"
                        ctx.stroke()

                        const ma = (min * Math.PI) / 30
                        ctx.beginPath()
                        ctx.moveTo(cx, cy)
                        ctx.lineTo(cx + Math.sin(ma) * (r * 0.76), cy - Math.cos(ma) * (r * 0.76))
                        ctx.lineWidth = 1.6
                        ctx.strokeStyle = isNight ? "#ffffff" : "#1d1d1f"
                        ctx.stroke()

                        const sa = (sec * Math.PI) / 30
                        ctx.beginPath()
                        ctx.moveTo(cx, cy)
                        ctx.lineTo(cx + Math.sin(sa) * (r * 0.8), cy - Math.cos(sa) * (r * 0.8))
                        ctx.lineWidth = 1
                        ctx.strokeStyle = "#ff3b30"
                        ctx.stroke()
                    }
                }

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: clockRoot.cities[clockRoot.cityIndex].name
                    color: today.fgSecondary
                    font.family: today.fontFamily
                    font.pixelSize: 12
                }
            }

            Text {
                anchors.right: parent.right
                anchors.rightMargin: 20
                anchors.verticalCenter: parent.verticalCenter
                text: Qt.formatTime(clockRoot.cityTime(), "h:mm AP")
                color: today.fgPrimary
                font.family: today.fontFamily
                font.pixelSize: 22
                font.weight: Font.Light
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    clockRoot.cityIndex = (clockRoot.cityIndex + 1) % clockRoot.cities.length
                    clockFace.requestPaint()
                }
            }
        }
    }
}
