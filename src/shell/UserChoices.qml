// What the user changes while using the desktop, kept between sessions.
//
// The config holds the defaults and is not the shell's to write; changes go
// to a user file holding only what differs. src/session/user_choices.py
// overlays that file at session start; this object overlays later changes:
//
//   choices.value("dock", "groups")        what holds now
//   choices.set("dock", "groups", groups)  change it, and remember

import QtQuick
import Quickshell
import Quickshell.Io

Item {
    id: choices

    required property var settings
    // The desktop config without the user's file: what holds for a key the
    // file leaves out, also after a reset took it out. (settings.config has
    // the file as it was at session start overlaid.)
    readonly property var defaults: settings.default_config ?? settings.config

    // The user's file as it is now: { table: { key: value } }.
    property var changed: ({})

    function value(table, key) {
        const changedTable = changed[table]
        if (changedTable !== undefined && changedTable[key] !== undefined) {
            return changedTable[key]
        }
        return (defaults[table] ?? ({}))[key]
    }

    function set(table, key, newValue) {
        setValues(table, { [key]: newValue })
    }

    function setValues(table, values) {
        // A new object, so bindings to `changed` re-evaluate.
        const next = Object.assign({}, changed)
        next[table] = Object.assign({}, next[table] ?? ({}), values)
        changed = next

        const kept = readFile()
        kept[table] = Object.assign({}, kept[table] ?? ({}), values)
        file.setText(JSON.stringify(kept, null, 1) + "\n")
        // FileView's watcher does not report our own writes (at least to a file
        // that did not exist before), so the compositor is told from here.
        tellCompositor(kept)
    }

    // The file as an object; empty if missing or not valid JSON.
    function readFile() {
        try {
            const held = JSON.parse(file.text())
            return (typeof held === "object" && held !== null) ? held : {}
        } catch (error) {
            return {}
        }
    }

    FileView {
        id: file
        path: choices.settings.user_choices_file ?? ""
        blockLoading: true
        printErrors: false

        // The settings window writes the file too; follow it at once.
        watchChanges: true
        onFileChanged: reload()
        onLoaded: {
            const held = choices.readFile()
            choices.changed = held
            choices.tellCompositor(held)
        }
    }

    // These tables belong to the compositor, which reads them from a settings
    // file the session writes; `mavernix-reconfigure` rewrites it when the
    // user's file changes in one of them.

    readonly property var compositorTables:
        ["input", "idle", "commands", "shortcuts", "gestures", "display", "window", "desktops", "blur", "power", "game_keys"]
    // These tables as last given to the compositor, as JSON text; unset until
    // the file has been read once.
    property var givenToCompositor: undefined

    // Without a file nothing is loaded, so record the "no changes" state here.
    Component.onCompleted: {
        if (givenToCompositor === undefined) {
            tellCompositor(readFile())
        }
    }

    function tellCompositor(held) {
        const part = {}
        for (const table of compositorTables) {
            if (held[table] !== undefined) {
                part[table] = held[table]
            }
        }
        // Unset in the user's file, these are the desktop config's.
        part.panel_translucency = held.panel?.translucent_menu_bar
            ?? defaults.panel?.translucent_menu_bar ?? false
        // Reflections load a compositor plugin and move the shelf to a surface
        // of its own, which the blur and the still surfaces match by name.
        part.dock_reflections = held.dock?.window_reflections
            ?? defaults.dock?.window_reflections ?? false
        const text = JSON.stringify(part)
        if (givenToCompositor !== undefined && text !== givenToCompositor) {
            const before = JSON.parse(givenToCompositor)
            // Which surfaces blur, not how much: a slider's step needs no new shell.
            const blurred = blur => JSON.stringify(["panel", "dock", "menu_bar", "dock_shelf"].map(key => (blur ?? ({}))[key]))
            const blurChanged = blurred(before.blur) !== blurred(part.blur)
                || before.panel_translucency !== part.panel_translucency
                || before.dock_reflections !== part.dock_reflections
            Quickshell.execDetached(blurChanged
                ? ["mavernix-reconfigure", "--restart-shell"] : ["mavernix-reconfigure"])
        }
        givenToCompositor = text
    }
}
