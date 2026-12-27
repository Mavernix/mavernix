import QtQuick
import Quickshell.Io
import "ThemeValues.js" as ThemeValues

Item {
    id: root
    width: 224
    height: 168

    property var widgetConfig: ({})
    property bool useGridBackdrop: false
    signal configChanged(var cfg)

    property int cpuPct: 0
    property int memPct: 0
    property string batText: "AC"
    property double prevTotal: 0
    property double prevIdle: 0

    Process {
        id: statsProc
        command: ["sh", "-c",
            "head -n1 /proc/stat; grep -E '^(MemTotal|MemAvailable):' /proc/meminfo; "
            + "cat /sys/class/power_supply/BAT*/capacity 2>/dev/null | head -n1"]
        stdout: StdioCollector {
            onStreamFinished: {
                const lines = text.trim().split("\n")
                if (lines.length > 0 && lines[0].startsWith("cpu ")) {
                    const parts = lines[0].trim().split(/\s+/).slice(1).map(Number)
                    const idle = (parts[3] || 0) + (parts[4] || 0)
                    const total = parts.reduce((a, b) => a + (b || 0), 0)
                    if (root.prevTotal > 0 && total > root.prevTotal) {
                        root.cpuPct = Math.round(100 * (1 - (idle - root.prevIdle) / (total - root.prevTotal)))
                    }
                    root.prevTotal = total
                    root.prevIdle = idle
                }
                let memTotal = 0, memAvail = 0
                for (const line of lines) {
                    if (line.startsWith("MemTotal:")) memTotal = parseInt(line.replace(/\D+/g, ""), 10)
                    if (line.startsWith("MemAvailable:")) memAvail = parseInt(line.replace(/\D+/g, ""), 10)
                }
                if (memTotal > 0) {
                    root.memPct = Math.round(100 * (memTotal - memAvail) / memTotal)
                }
                const last = lines[lines.length - 1]
                if (last && /^\d+$/.test(last.trim())) {
                    root.batText = last.trim() + "%"
                }
            }
        }
    }

    Timer {
        interval: 2000
        running: root.visible
        repeat: true
        triggeredOnStart: true
        onTriggered: statsProc.running = true
    }

    Rectangle {
        anchors.fill: parent
        radius: 14
        color: ThemeValues.color(root.useGridBackdrop ? "#222428f0" : "#1c1c20d9")
        border.color: ThemeValues.color("#ffffff28")
        border.width: 1

        Column {
            anchors.fill: parent
            anchors.margins: 14
            spacing: 12

            Text {
                text: "System Monitor"
                color: "#ffffff"
                font.pixelSize: 13
                font.bold: true
            }

            Repeater {
                model: [
                    { label: "CPU", value: root.cpuPct, barColor: "#0a84ff", text: root.cpuPct + "%" },
                    { label: "Memory", value: root.memPct, barColor: "#30d158", text: root.memPct + "%" },
                    { label: "Battery", value: parseInt(root.batText, 10) || 100, barColor: "#ffd60a", text: root.batText }
                ]

                Column {
                    required property var modelData
                    width: parent.width
                    spacing: 4

                    Row {
                        width: parent.width
                        Text {
                            text: modelData.label
                            color: ThemeValues.color("#ffffffcc")
                            font.pixelSize: 11
                            width: parent.width - 42
                        }
                        Text {
                            text: modelData.text
                            color: "#ffffff"
                            font.pixelSize: 11
                            font.bold: true
                            horizontalAlignment: Text.AlignRight
                            width: 42
                        }
                    }

                    Rectangle {
                        width: parent.width
                        height: 6
                        radius: 3
                        color: ThemeValues.color("#ffffff1e")
                        Rectangle {
                            width: parent.width * Math.max(0, Math.min(100, modelData.value)) / 100
                            height: parent.height
                            radius: 3
                            color: modelData.barColor
                        }
                    }
                }
            }
        }
    }
}
