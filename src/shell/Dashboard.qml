// A widget dashboard space on the far left (workspace 0):
// - "grid" backdrop: dark perforated grid
// - "blur" backdrop: blurred desktop wallpaper with 96px overscan clip
// Widgets are persisted to ~/.config/mavernix/dashboard.json.

import QtQuick
import QtQuick.Effects
import Quickshell
import Quickshell.Io
import Quickshell.Wayland
import Shell.Native
import "ThemeValues.js" as ThemeValues

PanelWindow {
    id: dashboard

    WlrLayershell.namespace: "desktop-dashboard"
    WlrLayershell.layer: WlrLayer.Bottom
    WlrLayershell.keyboardFocus: active ? WlrKeyboardFocus.OnDemand : WlrKeyboardFocus.None

    required property var settings
    required property var desktopFill
    required property var choices

    readonly property string backdropMode:
        settings.theme.dashboard?.backdrop ?? (choices?.value("dashboard", "backdrop") ?? "blur")
    readonly property bool useGridBackdrop: backdropMode === "grid"
    readonly property bool isDark: (settings.theme.appearance ?? "") === "dark"
        || (settings.theme.theme?.dark ?? false)

    readonly property bool dashboardEnabled: true
    readonly property bool active: desktops.current === 0
    readonly property int panelHeight: settings.theme.panel?.height ?? 24
    property int lastDesktop: 1
    property bool trayOpen: false
    property bool removeMode: false
    property bool initialJumpDone: false

    Desktops {
        id: desktops
        screenName: dashboard.screen?.name ?? ""
        onChanged: {
            if (desktops.current > 0) {
                dashboard.lastDesktop = desktops.current
            }
            if (!dashboard.initialJumpDone && desktops.count > 1) {
                if (!startupSentinel.checked) {
                    startupSentinel.reload()
                } else if (startupSentinel.needsJump) {
                    startupSentinel.needsJump = false
                    dashboard.initialJumpDone = true
                    if (desktops.current === 0) {
                        desktops.show(1)
                    }
                } else {
                    dashboard.initialJumpDone = true
                }
            }
        }
    }

    // Start fresh logins on Desktop 1 (workspace 1) rather than Dashboard (workspace 0),
    // without jumping away on shell restarts.
    FileView {
        id: startupSentinel
        path: (Quickshell.env("XDG_RUNTIME_DIR") || "/tmp") + "/mavernix/dashboard-started"
        property bool checked: false
        property bool needsJump: false
        onLoaded: {
            checked = true
            dashboard.initialJumpDone = true
        }
        onLoadFailed: {
            checked = true
            if (dashboard.dashboardEnabled && desktops.count > 1) {
                dashboard.initialJumpDone = true
                if (desktops.current === 0) {
                    desktops.show(1)
                }
            } else {
                needsJump = true
            }
            setText("1\n")
        }
    }

    function toggle() {
        if (!dashboardEnabled) {
            return
        }
        if (desktops.current === 0) {
            desktops.show(lastDesktop >= 1 && lastDesktop < desktops.count ? lastDesktop : 1)
        } else {
            lastDesktop = desktops.current
            desktops.show(0)
        }
    }

    anchors {
        top: true
        bottom: true
        left: true
        right: true
    }
    exclusionMode: ExclusionMode.Ignore
    exclusiveZone: 0
    color: "transparent"
    visible: active

    // --- Widget state & persistence ---------------------------------------------

    readonly property string statePath:
        (Quickshell.env("XDG_CONFIG_HOME") || (Quickshell.env("HOME") + "/.config"))
        + "/mavernix/dashboard.json"

    property var widgets: []
    property int nextId: 1

    function defaultWidgets() {
        return [
            { id: 1, type: "clock", x: 90, y: 70, config: { tzOffset: 0, city: "Local" } },
            { id: 2, type: "weather", x: 310, y: 70, config: { city: "San Francisco", lat: 37.7749, lon: -122.4194 } },
            { id: 3, type: "calendar", x: 580, y: 70, config: {} },
            { id: 4, type: "calculator", x: 90, y: 290, config: {} },
            { id: 5, type: "stickies", x: 310, y: 270, config: { text: "Welcome to Dashboard!", color: "#fef08a" } },
            { id: 6, type: "monitor", x: 580, y: 290, config: {} }
        ]
    }

    function saveWidgets() {
        widgetsFile.setText(JSON.stringify({ nextId: nextId, widgets: widgets }, null, 2))
    }

    function addWidget(type) {
        const id = nextId++
        const offset = (widgets.length % 6) * 28
        const defaults = {
            clock: { tzOffset: 0, city: "Local" },
            weather: { city: "San Francisco", lat: 37.7749, lon: -122.4194 },
            calendar: {},
            calculator: {},
            stickies: { text: "", color: "#fef08a" },
            monitor: {}
        }
        const entry = {
            id: id,
            type: type,
            x: 140 + offset,
            y: 120 + offset,
            config: defaults[type] ?? {}
        }
        widgets = widgets.concat([entry])
        saveWidgets()
    }

    function removeWidget(id) {
        widgets = widgets.filter(w => w.id !== id)
        saveWidgets()
    }

    function updateWidgetPos(id, x, y) {
        const updated = widgets.map(w => w.id === id ? Object.assign({}, w, { x: x, y: y }) : w)
        widgets = updated
        saveWidgets()
    }

    function updateWidgetConfig(id, cfg) {
        const updated = widgets.map(w => w.id === id ? Object.assign({}, w, { config: cfg }) : w)
        widgets = updated
        saveWidgets()
    }

    FileView {
        id: widgetsFile
        path: dashboard.statePath
        onLoaded: {
            try {
                const parsed = JSON.parse(text())
                if (Array.isArray(parsed.widgets)) {
                    dashboard.widgets = parsed.widgets
                    dashboard.nextId = parsed.nextId ?? (parsed.widgets.length + 1)
                    return
                }
            } catch (e) {}
            dashboard.widgets = dashboard.defaultWidgets()
            dashboard.nextId = 7
        }
        onLoadFailed: {
            dashboard.widgets = dashboard.defaultWidgets()
            dashboard.nextId = 7
            dashboard.saveWidgets()
        }
    }

    // --- Backdrop: perforated grid vs blurred wallpaper -------------------------

    // Blurred wallpaper backdrop
    Loader {
        anchors.fill: parent
        active: dashboard.active && !dashboard.useGridBackdrop
        sourceComponent: Item {
            anchors.fill: parent
            clip: true
            Fill {
                anchors.fill: parent
                anchors.margins: -96
                fill: dashboard.desktopFill
                themeDirectory: dashboard.settings.theme_directory
                layer.enabled: true
                layer.effect: MultiEffect {
                    readonly property real baseOffset: dashboard.settings.theme.blur?.offset ?? 1.7
                    readonly property real chosenOffset: dashboard.choices?.value("blur", "offset") ?? baseOffset
                    readonly property real blurScale: baseOffset > 0 ? chosenOffset / baseOffset : 1.0
                    blurEnabled: true
                    blurMax: 64
                    blur: Math.min(1, 0.55 * blurScale)
                    autoPaddingEnabled: false
                }
            }
            Rectangle {
                anchors.fill: parent
                color: ThemeValues.color(dashboard.isDark ? "#00000059" : "#0000002e")
            }
        }
    }

    // Perforated grid backdrop
    Rectangle {
        visible: dashboard.active && dashboard.useGridBackdrop
        anchors.fill: parent
        color: "#1e1f22"

        Canvas {
            anchors.fill: parent
            onPaint: {
                const ctx = getContext("2d")
                ctx.clearRect(0, 0, width, height)
                const step = 18
                for (let y = 9; y < height; y += step) {
                    for (let x = 9; x < width; x += step) {
                        ctx.fillStyle = "#121316"
                        ctx.beginPath()
                        ctx.arc(x, y, 2.2, 0, Math.PI * 2)
                        ctx.fill()
                        ctx.fillStyle = "#2b2d32"
                        ctx.beginPath()
                        ctx.arc(x, y + 1, 1.2, 0, Math.PI * 2)
                        ctx.fill()
                    }
                }
            }
        }
    }

    // Click empty background to close widget tray / remove mode
    MouseArea {
        anchors.fill: parent
        onClicked: {
            dashboard.trayOpen = false
            dashboard.removeMode = false
        }
    }

    // --- Widgets layer ----------------------------------------------------------

    Repeater {
        model: dashboard.widgets

        Item {
            id: widgetHost
            required property var modelData
            x: modelData.x
            y: modelData.y
            width: loader.item ? loader.item.width : 180
            height: loader.item ? loader.item.height : 180

            // Drag handle across the widget surface
            DragHandler {
                id: dragger
                target: widgetHost
                onActiveChanged: {
                    if (!active) {
                        const nx = Math.max(8, Math.min(dashboard.width - widgetHost.width - 8, Math.round(widgetHost.x)))
                        const ny = Math.max(dashboard.panelHeight + 8, Math.min(dashboard.height - widgetHost.height - 90, Math.round(widgetHost.y)))
                        widgetHost.x = nx
                        widgetHost.y = ny
                        dashboard.updateWidgetPos(widgetHost.modelData.id, nx, ny)
                    }
                }
            }

            Loader {
                id: loader
                source: {
                    switch (widgetHost.modelData.type) {
                    case "clock": return "DashboardClock.qml"
                    case "weather": return "DashboardWeather.qml"
                    case "calendar": return "DashboardCalendar.qml"
                    case "calculator": return "DashboardCalculator.qml"
                    case "stickies": return "DashboardStickies.qml"
                    case "monitor": return "DashboardMonitor.qml"
                    default: return ""
                    }
                }
                onLoaded: {
                    if (item) {
                        item.widgetConfig = widgetHost.modelData.config ?? ({})
                        item.useGridBackdrop = Qt.binding(() => dashboard.useGridBackdrop)
                        if (item.hasOwnProperty("themeDir")) {
                            item.themeDir = Qt.binding(() => dashboard.settings.theme_directory)
                        }
                        item.configChanged.connect(function(cfg) {
                            dashboard.updateWidgetConfig(widgetHost.modelData.id, cfg)
                        })
                    }
                }
            }

            // Classic close badge when widget tray or remove mode is active
            Item {
                visible: dashboard.trayOpen || dashboard.removeMode
                x: -11
                y: -11
                width: 30
                height: 30
                z: 10

                Image {
                    id: closeBoxImg
                    anchors.fill: parent
                    source: "file://" + dashboard.settings.theme_directory + "/images/dashboard/"
                        + (closeMouse.pressed ? "closebox_pressed.png" : "closebox.png")
                    asynchronous: false
                }
                Rectangle {
                    visible: closeBoxImg.status !== Image.Ready
                    anchors.centerIn: parent
                    width: 22
                    height: 22
                    radius: 11
                    color: "#1a1a1d"
                    border.color: ThemeValues.color("#ffffffcc")
                    border.width: 2

                    Text {
                        anchors.centerIn: parent
                        text: "×"
                        color: "#ffffff"
                        font.pixelSize: 14
                        font.bold: true
                    }
                }
                MouseArea {
                    id: closeMouse
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: dashboard.removeWidget(widgetHost.modelData.id)
                }
            }
        }
    }

    // --- Bottom-left '+' button & widget tray -----------------------------------

    Rectangle {
        id: trayBar
        visible: dashboard.trayOpen
        anchors.bottom: addButton.top
        anchors.bottomMargin: 12
        anchors.left: parent.left
        anchors.leftMargin: 24
        width: trayRow.width + 28
        height: 82
        radius: 14
        color: ThemeValues.color("#18181cd9")
        border.color: ThemeValues.color("#ffffff26")
        border.width: 1

        Row {
            id: trayRow
            anchors.centerIn: parent
            spacing: 14

            Repeater {
                model: [
                    { type: "clock", label: "Clock", icon: "🕒" },
                    { type: "weather", label: "Weather", icon: "⛅" },
                    { type: "calendar", label: "Calendar", icon: "📅" },
                    { type: "calculator", label: "Calculator", icon: "🧮" },
                    { type: "stickies", label: "Stickies", icon: "📝" },
                    { type: "monitor", label: "System", icon: "📊" }
                ]

                Rectangle {
                    required property var modelData
                    width: 68
                    height: 62
                    radius: 10
                    color: trayItemMouse.containsMouse ? ThemeValues.color("#ffffff24") : ThemeValues.color("#ffffff0c")

                    Column {
                        anchors.centerIn: parent
                        spacing: 4
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: modelData.icon
                            font.pixelSize: 22
                        }
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: modelData.label
                            color: "#f2f2f7"
                            font.pixelSize: 11
                        }
                    }

                    MouseArea {
                        id: trayItemMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: dashboard.addWidget(modelData.type)
                    }
                }
            }
        }
    }

    Row {
        id: addButton
        anchors.left: parent.left
        anchors.leftMargin: 24
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 86
        spacing: 10

        Rectangle {
            width: 32
            height: 32
            radius: 16
            color: addMouse.containsMouse ? ThemeValues.color("#ffffff38") : ThemeValues.color("#18181c99")
            border.color: ThemeValues.color("#ffffffb0")
            border.width: 1.5

            Text {
                anchors.centerIn: parent
                text: "+"
                color: "#ffffff"
                font.pixelSize: 20
                font.weight: Font.Light
            }

            MouseArea {
                id: addMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: dashboard.trayOpen = !dashboard.trayOpen
            }
        }

        Rectangle {
            width: 32
            height: 32
            radius: 16
            color: removeMouse.containsMouse || dashboard.removeMode
                ? ThemeValues.color("#ffffff38")
                : ThemeValues.color("#18181c99")
            border.color: ThemeValues.color("#ffffffb0")
            border.width: 1.5

            Text {
                anchors.centerIn: parent
                text: "−"
                color: "#ffffff"
                font.pixelSize: 20
                font.weight: Font.Light
            }

            MouseArea {
                id: removeMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: dashboard.removeMode = !dashboard.removeMode
            }
        }
    }

    Rectangle {
        anchors.right: parent.right
        anchors.rightMargin: 24
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 86
        width: 32
        height: 32
        radius: 16
        color: exitMouse.containsMouse ? ThemeValues.color("#ffffff38") : ThemeValues.color("#18181c99")
        border.color: ThemeValues.color("#ffffffb0")
        border.width: 1.5

        Text {
            anchors.centerIn: parent
            text: "›"
            color: "#ffffff"
            font.pixelSize: 22
            font.weight: Font.Light
        }

        MouseArea {
            id: exitMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: dashboard.toggle()
        }
    }
}
