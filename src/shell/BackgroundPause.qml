// Watches active windows and invokes `mavernix-background-pause` so idle
// background apps are gently throttled via cgroups v2 while audio, camera,
// and active foreground apps remain responsive.

import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Wayland

Item {
    id: controller

    required property var settings
    property var choices: null

    readonly property bool enabled: choices?.value("power", "background_pause")
        ?? (settings.config.power?.background_pause ?? false)
    readonly property var excludeList: choices?.value("power", "background_pause_exclude")
        ?? (settings.config.power?.background_pause_exclude ?? [])
    readonly property int graceSeconds: choices?.value("power", "background_pause_grace_seconds")
        ?? (settings.config.power?.background_pause_grace_seconds ?? 20)

    function activeAppIds() {
        const seen = {}
        const ids = []
        const add = id => {
            const s = String(id ?? "").trim()
            if (s !== "" && !seen[s]) {
                seen[s] = true
                ids.push(s)
            }
        }
        const active = ToplevelManager.activeToplevel
        if (active) {
            add(active.appId)
        }
        for (const w of ToplevelManager.toplevels.values) {
            if (w.activated && !w.minimized) {
                add(w.appId)
            }
        }
        return ids.join(",")
    }

    property bool pendingSync: false
    property string pendingWakeIds: ""
    property string lastActiveApps: ""

    function wakeActive(ids) {
        if (!enabled || ids === "") {
            return
        }
        if (waker.running) {
            pendingWakeIds = ids
            return
        }
        pendingWakeIds = ""
        waker.command = ["mavernix-background-pause", "--wake", ids]
        waker.running = true
    }

    function sync(wakeOnly) {
        if (runner.running) {
            pendingSync = true
            return
        }
        pendingSync = false
        if (wakeOnly || !enabled) {
            runner.command = ["mavernix-background-pause", "--wake-all"]
        } else {
            const ex = Array.isArray(excludeList) ? excludeList.join(",") : ""
            runner.command = [
                "mavernix-background-pause",
                "--active", activeAppIds(),
                "--exclude", ex,
                "--grace", String(graceSeconds)
            ]
        }
        runner.running = true
    }

    Process {
        id: waker
        onExited: {
            if (controller.pendingWakeIds !== "") {
                const next = controller.pendingWakeIds
                controller.pendingWakeIds = ""
                controller.wakeActive(next)
            }
        }
    }

    Process {
        id: runner
        onExited: {
            if (controller.pendingSync) {
                controller.sync(!controller.enabled)
            }
        }
    }

    Timer {
        id: focusDebounce
        interval: 400
        repeat: false
        onTriggered: {
            if (controller.enabled) {
                controller.sync(false)
            }
        }
    }

    Timer {
        id: pollTimer
        interval: 20000
        running: controller.enabled
        repeat: true
        onTriggered: controller.sync(false)
    }

    Connections {
        target: ToplevelManager
        function onActiveToplevelChanged() {
            if (!controller.enabled) {
                return
            }
            const ids = controller.activeAppIds()
            // Ignore transient focus loss from exclusive overlays (overview, menus, search).
            if (ids === "") {
                return
            }
            if (ids !== controller.lastActiveApps) {
                controller.lastActiveApps = ids
                controller.wakeActive(ids)
                focusDebounce.restart()
            }
        }
    }

    onEnabledChanged: {
        pendingWakeIds = ""
        focusDebounce.stop()
        sync(!enabled)
    }
    Component.onDestruction: {
        if (enabled) {
            Quickshell.execDetached(["mavernix-background-pause", "--wake-all"])
        }
    }
}
