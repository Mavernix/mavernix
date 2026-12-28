// A row of panel items, built from a list of names in the config:
//   "logo", "app_name", "menus", "clock", or the name of a status item file
//   NAME.qml from panel.item_folders, an extension or status/
//   (docs/panel-items.md). Unknown names are shown in brackets so that a
//   typo in the config is visible.

import QtQuick
import Quickshell
import Quickshell.Wayland
import Shell.Native
import "ApplicationEntry.js" as ApplicationEntry
import "ApplicationName.js" as ApplicationName
import "StartProgram.js" as StartProgram
import "ThemeValues.js" as ThemeValues

Row {
    id: row

    required property var names
    required property var panel

    spacing: panel.looks.item_spacing

    // Status items stand at their own spacing (panel.status.spacing). The row
    // adds its usual spacing after every item, so each is resized by the
    // difference, except the last, whose picture must end where the row ends.
    readonly property real statusSpacing: (panel.looks.status ?? ({})).spacing ?? spacing
    readonly property int lastShownIndex: {
        for (let index = items.count - 1; index >= 0; index--) {
            const loader = items.itemAt(index)
            if (loader !== null && loader.visible) {
                return index
            }
        }
        return -1
    }
    function statusGapAdjustment(index) {
        return index === lastShownIndex ? 0 : statusSpacing - spacing
    }

    // The active window's desktop entry, or null.
    readonly property var activeEntry: {
        const window = ToplevelManager.activeToplevel
        return window !== null ? ApplicationEntry.of(DesktopEntries, window.appId) : null
    }

    // The active window's application name, from its desktop entry if any.
    readonly property string activeApplicationName: {
        if (showsDesktopMenus) {
            const customDesktop = panel.shell?.desktopName ?? ""
            const defaultDesktop = panel.settings?.default_config?.desktop_menus?.name ?? "Desktop"
            if (showsFinderDesktopMenus && (customDesktop === "" || customDesktop === defaultDesktop)) {
                const fmEntry = ApplicationEntry.of(DesktopEntries, "mavernix-finder")
                const fmName = ApplicationName.of(fmEntry, panel.choices)
                if (fmName) {
                    return fmName
                }
            }
            return customDesktop || desktopMenus?.name || (showsFinderDesktopMenus ? "Files" : "")
        }
        const window = ToplevelManager.activeToplevel
        if (window === null) {
            return ""
        }
        return ApplicationName.of(activeEntry, panel.choices) ?? window.appId
    }

    // While no window is active, prefer Finder's exported DesktopMenu over
    // D-Bus (File, Edit, View, Go, Window, Help) and fall back to the config's
    // [desktop_menus] (docs/configuration.md) if Finder is not available.
    readonly property var desktopMenus: panel.settings?.config?.desktop_menus ?? null
    readonly property bool showsFinderDesktopMenus:
        ToplevelManager.activeToplevel === null && (panel.applicationMenu?.items ?? []).length > 0
    readonly property bool showsConfigDesktopMenus:
        desktopMenus !== null && ToplevelManager.activeToplevel === null && !showsFinderDesktopMenus
    readonly property bool showsDesktopMenus:
        showsFinderDesktopMenus || showsConfigDesktopMenus

    // Entry ids start at a multiple of this per menu, so an id tells its menu.
    readonly property int entriesPerMenu: 1000

    readonly property var desktopMenuItems: {
        if (desktopMenus === null) {
            return []
        }
        return (desktopMenus.menus ?? []).map((menu, menuNumber) => ({
            id: (menuNumber + 1) * entriesPerMenu,
            label: menu.title ?? "",
            enabled: true, separator: false, checkable: false, checked: false, shortcut: [],
            children: (menu.entries ?? []).map((entry, entryNumber) => ({
                id: (menuNumber + 1) * entriesPerMenu + entryNumber + 1,
                label: entry.label ?? "",
                // Emptying an empty wastebasket is greyed, as there is nothing to do.
                enabled: (entry.command !== undefined || entry.action !== undefined)
                         && !(entry.action === "empty_trash" && (panel.shell?.trashIsEmpty ?? false)),
                separator: entry.separator ?? false,
                checkable: false, checked: false, shortcut: [], children: []
            }))
        }))
    }

    function runDesktopEntry(id) {
        const menu = (desktopMenus.menus ?? [])[Math.floor(id / entriesPerMenu) - 1]
        const entry = (menu?.entries ?? [])[id % entriesPerMenu - 1]
        if (entry?.action !== undefined) {
            panel.shell?.run(entry.action)
        } else if (entry?.command !== undefined) {
            // Commands do not pass through a shell, so "~" is expanded here.
            const home = Quickshell.env("HOME")
            const command = entry.command.map(word => word.startsWith("~") ? home + word.substring(1) : word)
            panel.runEntry({ command: command, confirm: entry.confirm })
        }
    }

    function chooseMenuEntry(id) {
        if (showsConfigDesktopMenus) {
            runDesktopEntry(id)
        } else {
            panel.applicationMenu.activate(id)
        }
    }
    function menuAboutToShow(id) {
        if (!showsConfigDesktopMenus) {
            panel.applicationMenu.aboutToShow(id)
        }
    }

    // If the first menu is titled like the application, it is the app's own
    // menu: its entries go under the app name title, and the row starts after it.
    // An app renamed by the user still titles it with its own name.
    // The desktop's first menu is always its own, whatever it is called, so
    // that renaming the desktop (Settings, Desktop) keeps it under the name.
    readonly property var applicationMenus:
        showsConfigDesktopMenus ? desktopMenuItems : (panel.applicationMenu?.items ?? [])
    readonly property var ownMenu: {
        if (applicationMenus.length === 0 || activeApplicationName === "") {
            return null
        }
        const label = String(applicationMenus[0].label ?? "").replace(/&/g, "")
        if (showsDesktopMenus || label === activeApplicationName || label === activeEntry?.name) {
            return applicationMenus[0]
        }
        return null
    }
    readonly property int firstOrdinaryMenu: ownMenu !== null ? 1 : 0

    readonly property string clockFormat:
        panel.choices?.value("panel", "clock_format") ?? panel.layout.clock_format ?? "hh:mm"
    SystemClock {
        id: clock
        // Ticks each second only for a format that shows seconds ("ss",
        // "s"; text in quotes aside).
        precision: /s/.test(row.clockFormat.replace(/'[^']*'/g, "")) ? SystemClock.Seconds
                                                                     : SystemClock.Minutes
    }

    Repeater {
        id: items
        model: row.names

        Loader {
            required property string modelData
            required property int index
            property int itemIndex: index
            anchors.verticalCenter: parent.verticalCenter
            visible: item === null || (item.shown ?? true)

            sourceComponent: {
                switch (modelData) {
                case "logo": return logoItem
                case "app_name": return appNameItem
                case "menus": return menusItem
                case "clock": return clockItem
                default: return statusItemHolder
                }
            }

            property string itemName: modelData
        }
    }

    component PanelText: Text {
        color: ThemeValues.color(row.panel.looks.text_color)
        font.family: row.panel.font.family
        font.pixelSize: row.panel.font.size
        verticalAlignment: Text.AlignVCenter
    }

    Component {
        id: logoItem
        Item {
            visible: row.panel.looks.logo !== undefined

            // panel.logo_spacing: another gap after the logo, since logo pictures often
            // carry margins; the item is resized by the difference.
            readonly property real gapAdjustment:
                (row.panel.looks.logo_spacing ?? row.spacing) - row.spacing
            width: logoTitle.width + gapAdjustment
            height: row.height

            // Entries from panel.logo_menu; without any, the logo is only a picture.
            readonly property var entries: row.panel.layout.logo_menu ?? []
            readonly property var dockWords: row.panel.settings.config.dock?.words ?? ({})
            readonly property var panelWords: row.panel.layout.logo_words ?? ({})
            readonly property string userLabel:
                row.panel.settings.user?.full_name || row.panel.settings.user?.name || ""

            IconSource {
                id: logoIcons
                choices: row.panel.choices
            }

            RecentItems {
                id: recentItems
            }

            property var recentAppIds: []
            function noteRecentWindow(window) {
                if (window === null || (window.appId ?? "") === "") {
                    return
                }
                const entry = ApplicationEntry.of(DesktopEntries, window.appId)
                if (entry === null) {
                    return
                }
                recentAppIds = [entry.id].concat(recentAppIds.filter(id => id !== entry.id)).slice(0, 10)
            }
            Component.onCompleted: {
                for (const window of ToplevelManager.toplevels.values) {
                    noteRecentWindow(window)
                }
            }
            Connections {
                target: ToplevelManager
                function onActiveToplevelChanged() {
                    logoBox.noteRecentWindow(ToplevelManager.activeToplevel)
                }
            }
            id: logoBox

            function formatLabel(text) {
                return (text ?? "").replace("{user}", userLabel)
            }

            function formattedEntry(entry) {
                if (entry.confirm === undefined) {
                    return entry
                }
                const confirm = Object.assign({}, entry.confirm, {
                    title: formatLabel(entry.confirm.title),
                    text: formatLabel(entry.confirm.text)
                })
                return Object.assign({}, entry, { confirm: confirm })
            }

            function menuRow(id, label, opts) {
                const o = opts ?? ({})
                return {
                    id: id,
                    label: label,
                    icon: o.icon ?? "",
                    enabled: o.enabled ?? true,
                    separator: o.separator ?? false,
                    checkable: o.checkable ?? false,
                    checked: o.checked ?? false,
                    shortcut: o.shortcut ?? [],
                    children: o.children ?? []
                }
            }

            function dockSubmenu() {
                const choices = row.panel.choices
                const autohide = choices?.value("dock", "autohide") ?? false
                const magnification = choices?.value("dock", "magnification") ?? false
                // The same default as the dock's (Dock.qml, minimizeIntoAppIcon).
                const minIntoIcon = choices?.value("dock", "minimize_into_app_icon")
                    ?? (row.panel.settings.config.dock?.minimize_into_app_icon ?? false)
                return [
                    menuRow(1000, autohide
                        ? (panelWords.dock_hiding_off ?? "Turn Hiding Off")
                        : (panelWords.dock_hiding_on ?? "Turn Hiding On")),
                    menuRow(1001, magnification
                        ? (dockWords.magnification_off ?? "Turn Magnification Off")
                        : (dockWords.magnification_on ?? "Turn Magnification On")),
                    menuRow(-1, "", { separator: true }),
                    menuRow(1002, dockWords.minimize_into_app_icon ?? "Minimize Windows into Application Icon", {
                        checkable: true,
                        checked: minIntoIcon
                    }),
                    menuRow(-1, "", { separator: true }),
                    menuRow(1003, dockWords.settings ?? "Dock Preferences…"),
                ]
            }

            property var listedRecentApps: []
            property var listedRecentDocs: []
            function recentSubmenu() {
                const apps = []
                for (const appId of recentAppIds) {
                    const desktopEntry = DesktopEntries.applications.values.find(c => c.id === appId)
                    if (desktopEntry !== undefined) {
                        apps.push(desktopEntry)
                    }
                }
                listedRecentApps = apps
                listedRecentDocs = recentItems.documents

                const items = [menuRow(-1, panelWords.recent_apps ?? "Applications", { enabled: false })]
                if (apps.length === 0) {
                    items.push(menuRow(-1, panelWords.recent_none_apps ?? "None", { enabled: false }))
                } else {
                    apps.forEach((app, i) => items.push(menuRow(2000 + i,
                        ApplicationName.of(app, row.panel.choices), { icon: logoIcons.forEntry(app) })))
                }
                items.push(menuRow(-1, "", { separator: true }))
                items.push(menuRow(-1, panelWords.recent_docs ?? "Documents", { enabled: false }))
                if (listedRecentDocs.length === 0) {
                    items.push(menuRow(-1, panelWords.recent_none_docs ?? "None", { enabled: false }))
                } else {
                    listedRecentDocs.forEach((doc, i) => items.push(menuRow(2100 + i,
                        doc.name, { icon: logoIcons.path(doc.icon, doc.genericIcon) })))
                }
                items.push(menuRow(-1, "", { separator: true }))
                items.push(menuRow(2200, panelWords.recent_clear ?? "Clear Menu", {
                    enabled: apps.length > 0 || listedRecentDocs.length > 0
                }))
                return items
            }

            PanelTitle {
                id: logoTitle
                panel: row.panel
                itemRow: row
                enabled: parent.entries.length > 0
                picture: row.panel.looks.logo ?? ""
                openPicture: row.panel.looks.logo_highlighted ?? ""
                boxOverhang: row.panel.looks.logo_highlight_overhang ?? row.spacing / 2

                // Entries are built when the menu opens so Dock toggles and Recent Items stay current.
                function rebuildMenu() {
                    menuItems = logoBox.entries.map((entry, index) => {
                        let children = []
                        if (entry.special === "dock") {
                            children = logoBox.dockSubmenu()
                        } else if (entry.special === "recent_items") {
                            children = logoBox.recentSubmenu()
                        }
                        return logoBox.menuRow(index, logoBox.formatLabel(entry.label), {
                            separator: entry.separator ?? false,
                            shortcut: entry.shortcut ?? [],
                            children: children
                        })
                    })
                }
                Component.onCompleted: rebuildMenu()
                onOpening: rebuildMenu()
                onChosen: id => {
                    if (id === 2200) {
                        logoBox.recentAppIds = []
                        recentItems.clearDocuments()
                    } else if (id >= 2100 && id < 2200) {
                        const doc = logoBox.listedRecentDocs[id - 2100]
                        if (doc !== undefined) {
                            const openCmd = row.panel.settings.config.dock?.open_command ?? ["gio", "open"]
                            Quickshell.execDetached(openCmd.concat([doc.path]))
                        }
                    } else if (id >= 2000 && id < 2100) {
                        const app = logoBox.listedRecentApps[id - 2000]
                        if (app !== undefined) {
                            // A running app is brought forward, not started
                            // again: an open window first, else a minimised one.
                            const windows = ToplevelManager.toplevels.values.filter(
                                w => ApplicationEntry.of(DesktopEntries, w.appId) === app)
                            const running = windows.find(w => !w.minimized) ?? windows[0]
                            if (running !== undefined) {
                                running.minimized = false
                                running.activate()
                            } else {
                                StartProgram.start(Quickshell, app, null)
                            }
                        }
                    } else if (id === 1000) {
                        const cur = row.panel.choices?.value("dock", "autohide") ?? false
                        row.panel.choices?.set("dock", "autohide", !cur)
                    } else if (id === 1001) {
                        const cur = row.panel.choices?.value("dock", "magnification") ?? false
                        row.panel.choices?.set("dock", "magnification", !cur)
                    } else if (id === 1002) {
                        const cur = row.panel.choices?.value("dock", "minimize_into_app_icon")
                            ?? (row.panel.settings.config.dock?.minimize_into_app_icon ?? false)
                        row.panel.choices?.set("dock", "minimize_into_app_icon", !cur)
                    } else if (id === 1003) {
                        Quickshell.execDetached(["mavernix-settings", "dock"])
                    } else if (id >= 0 && id < logoBox.entries.length) {
                        row.panel.runEntry(logoBox.formattedEntry(logoBox.entries[id]))
                    }
                }
            }
        }
    }

    Component {
        id: appNameItem
        PanelTitle {
            panel: row.panel
            itemRow: row
            visible: row.activeApplicationName !== ""
            text: row.activeApplicationName
            bold: row.panel.looks.app_name_bold ?? false

            // Every app gets "Quit" (worded by the config, %1 the app's name), after
            // the entries of its own menu if it has one. Apps number entries from 1,
            // so 0 is free for "Quit" and -1 for the separator.
            readonly property int quitId: 0
            readonly property var quitEntry: ({
                id: quitId,
                label: (row.panel.layout.quit_label ?? "Quit %1").arg(row.activeApplicationName),
                enabled: true, separator: false, checkable: false, checked: false,
                shortcut: [], children: []
            })
            readonly property var lineEntry: ({
                id: -1, label: "", enabled: true, separator: true, checkable: false, checked: false,
                shortcut: [], children: []
            })
            // The desktop has no window to close, so no "Quit".
            menuItems: {
                const own = row.ownMenu !== null ? row.ownMenu.children : []
                if (row.showsDesktopMenus) {
                    return own
                }
                return own.length > 0 ? own.concat([lineEntry, quitEntry]) : [quitEntry]
            }
            onOpening: {
                if (row.ownMenu !== null) {
                    row.menuAboutToShow(row.ownMenu.id)
                }
            }
            onChosen: id => {
                if (id === quitId) {
                    // [window] quit_closes_app: all of the program's windows, as on OS X.
                    if (row.panel.choices?.value("window", "quit_closes_app") ?? false) {
                        row.panel.shell.quitActiveApp()
                    } else {
                        ToplevelManager.activeToplevel?.close()
                    }
                } else {
                    row.chooseMenuEntry(id)
                }
            }
        }
    }

    Component {
        id: menusItem
        Item {
            width: titles.width
            height: row.height

            Row {
                id: titles
                spacing: row.spacing
                height: parent.height

                // Titles are made per position, not per menu object: applications re-send
                // their whole menu tree often, and rebuilt titles would forget being open.
                Repeater {
                    model: Math.max(0, row.applicationMenus.length - row.firstOrdinaryMenu)

                    PanelTitle {
                        required property int index
                        // Briefly undefined while a shorter menu bar replaces a longer one.
                        readonly property var topMenu: row.applicationMenus[index + row.firstOrdinaryMenu]

                        panel: row.panel
                        itemRow: row
                        text: topMenu?.label ?? ""
                        menuItems: topMenu?.children ?? []
                        hasLazyMenu: Boolean(topMenu?.hasSubmenu ?? false)
                        onOpening: {
                            if (topMenu !== undefined) {
                                row.menuAboutToShow(topMenu.id)
                            }
                        }
                        onChosen: id => row.chooseMenuEntry(id)
                    }
                }
            }
        }
    }

    Component {
        id: clockItem
        Item {
            width: clockTitle.width + row.statusGapAdjustment(parent.itemIndex)
            height: row.height

            PanelTitle {
                id: clockTitle
                panel: row.panel
                itemRow: row
                boxOverhang: row.statusSpacing / 2
                text: Qt.formatDateTime(clock.date, row.clockFormat)

                // A date line, if panel.clock_menu_date_format is set.
                readonly property string dateFormat: row.panel.layout.clock_menu_date_format ?? ""
                menuItems: dateFormat === "" ? [] : [{
                    id: 0,
                    label: clock.date.toLocaleDateString(Qt.locale(), dateFormat),
                    enabled: false, separator: false, checkable: false, checked: false,
                    shortcut: [], children: []
                }]
            }
        }
    }

    Component {
        id: statusItemHolder
        Item {
            id: holder

            readonly property string name: parent.itemName
            readonly property bool loaded: fileLoader.status === Loader.Ready
            readonly property bool shown: !loaded || (fileLoader.item.shown ?? true)

            // StatusItem's `gapBefore`: the item is shifted and the holder resized.
            readonly property real leadAdjustment:
                loaded && fileLoader.item.gapBefore !== undefined
                    ? fileLoader.item.gapBefore - row.statusSpacing : 0
            width: (loaded ? fileLoader.item.width : notFound.implicitWidth)
                + row.statusGapAdjustment(parent.itemIndex) + leadAdjustment
            height: row.height

            // An extension's item comes from a new folder when the extension is
            // updated, and is then loaded again from the start. A removed
            // extension's item is about to go, and is left as it is.
            readonly property string ofExtension: row.panel.extensions?.folderOfItem(name) ?? ""
            onFoldersChanged: {
                if (ofExtension === "") {
                    return
                }
                folderNumber = 0
                usesConfig = false
                tryFolder()
            }
            readonly property var folders: {
                const list = []
                for (const folder of (row.panel.layout.item_folders ?? [])) {
                    list.push("file://" + folder)
                }
                if (ofExtension !== "") {
                    list.push("file://" + ofExtension)
                }
                list.push(Qt.resolvedUrl("status"))
                return list
            }
            property int folderNumber: 0

            function tryFolder() {
                const file = folders[folderNumber] + "/" + name + ".qml"
                // The folders may be told as the item is made, and again when done.
                if (fileLoader.source.toString() === file) {
                    return
                }
                fileLoader.setSource(file, { panel: row.panel, itemRow: row })
            }

            // An item may be defined in the config alone (StatusFromConfig.qml); a file
            // of that name wins.
            readonly property var itemConfig: ((row.panel.settings.config.status ?? ({}))[name]) ?? ({})
            readonly property bool madeInConfig:
                itemConfig.command !== undefined || itemConfig.menu !== undefined
            property bool usesConfig: false
            function useConfig() {
                usesConfig = true
                fileLoader.setSource(Qt.resolvedUrl("StatusFromConfig.qml"),
                                     { panel: row.panel, itemRow: row, name: name })
            }

            Component.onCompleted: tryFolder()

            Loader {
                id: fileLoader
                x: holder.leadAdjustment
                height: parent.height
                onStatusChanged: {
                    if (status !== Loader.Error || holder.usesConfig) {
                        return
                    }
                    // Not in this folder: try the next, then the config.
                    if (holder.folderNumber + 1 < holder.folders.length) {
                        holder.folderNumber += 1
                        holder.tryFolder()
                    } else if (holder.madeInConfig) {
                        holder.useConfig()
                    }
                }
            }

            PanelText {
                id: notFound
                visible: fileLoader.status === Loader.Error
                anchors.verticalCenter: parent.verticalCenter
                text: "[" + holder.name + "?]"
            }
        }
    }
}
