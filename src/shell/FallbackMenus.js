// Generic actions for a window without an exported application menu.
.pragma library

const definitions = [
    { id: -1000, label: "File", entries: [
        { id: -1001, label: "New", shortcut: ["Control", "N"] },
        { id: -1002, label: "Open…", shortcut: ["Control", "O"] },
        { separator: true },
        { id: -1003, label: "Save", shortcut: ["Control", "S"] },
        { id: -1004, label: "Save As…", shortcut: ["Control", "Shift", "S"] },
        { separator: true },
        { id: -1005, label: "Close Window", windowAction: "close" }
    ] },
    { id: -2000, label: "Edit", entries: [
        { id: -2001, label: "Undo", shortcut: ["Control", "Z"] },
        { id: -2002, label: "Redo", shortcut: ["Control", "Shift", "Z"] },
        { separator: true },
        { id: -2003, label: "Cut", shortcut: ["Control", "X"] },
        { id: -2004, label: "Copy", shortcut: ["Control", "C"] },
        { id: -2005, label: "Paste", shortcut: ["Control", "V"] },
        { id: -2006, label: "Select All", shortcut: ["Control", "A"] }
    ] },
    { id: -3000, label: "View", entries: [
        { id: -3001, label: "Zoom In", shortcut: ["Control", "+"] },
        { id: -3002, label: "Zoom Out", shortcut: ["Control", "-"] },
        { id: -3003, label: "Actual Size", shortcut: ["Control", "0"] },
        { separator: true },
        { id: -3004, label: "Full Screen", windowAction: "fullscreen" }
    ] },
    { id: -4000, label: "Window", entries: [
        { id: -4001, label: "Minimize", windowAction: "minimize" },
        { id: -4002, label: "Zoom", windowAction: "maximize" }
    ] },
    { id: -5000, label: "Help", entries: [
        { id: -5001, label: "Application Help", shortcut: ["F1"] }
    ] }
]

function items(shortcutsAvailable) {
    return definitions.map(menu => ({
        id: menu.id, label: menu.label, enabled: true, separator: false,
        checkable: false, checked: false, shortcut: [],
        children: menu.entries.map(entry => ({
            id: entry.id ?? -1, label: entry.label ?? "",
            enabled: !entry.separator && (entry.windowAction !== undefined || shortcutsAvailable),
            separator: entry.separator ?? false, checkable: false, checked: false,
            shortcut: entry.shortcut ?? [], children: []
        }))
    }))
}

function action(id) {
    for (const menu of definitions) {
        const found = menu.entries.find(entry => entry.id === id)
        if (found) return found
    }
    return null
}
