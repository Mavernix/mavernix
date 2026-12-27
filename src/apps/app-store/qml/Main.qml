// The App Store's window: the toolbar, and under it the page that's showing,
// one of the three tabs (Featured, Installed, Updates) or an app's own page.
// ◀ and ▶ go through the pages shown before, like a browser's. While there's
// text in the search field, the apps that match it show instead.
//
// `settings` and `store` come from main.cpp; how the window looks and what it
// says come from Looks.qml. The window's frame and title bar are the
// compositor's, like any window's.

import QtQuick
import QtQuick.Window

Window {
    id: window

    // Under another name, so that Looks' own `settings` doesn't hide it.
    readonly property var desktopSettings: settings
    readonly property Looks looks: Looks {
        settings: window.desktopSettings
    }

    // What's showing: {tab} or {app: name}. `history` holds what was shown
    // before, `future` what ◀ went back from.
    property var shown: ({ tab: "featured" })
    property var history: []
    property var future: []
    readonly property bool sidebarMode: looks.value("layout") === "sidebar"
    readonly property string searchText: (sidebarMode ? sidebarSearch.text : toolbar.searchText).trim()

    onSearchTextChanged: searchDebounce.restart()
    Timer {
        id: searchDebounce
        interval: 350
        onTriggered: store.searchRemote(window.searchText)
    }

    readonly property var installedApps: store.apps.filter(app => app.installed_version !== "")
    readonly property var appsWithUpdates: installedApps.filter(app => app.installed_version !== app.version)

    function clearSearch() {
        toolbar.searchText = ""
        sidebarSearch.text = ""
    }

    function show(page) {
        clearSearch()
        history = history.concat([shown])
        future = []
        shown = page
    }

    function goBack() {
        clearSearch()
        future = future.concat([shown])
        shown = history[history.length - 1]
        history = history.slice(0, -1)
    }

    function goForward() {
        clearSearch()
        history = history.concat([shown])
        shown = future[future.length - 1]
        future = future.slice(0, -1)
    }

    function matchesSearch(app) {
        const wanted = searchText.toLowerCase()
        // "ext" finds every extension, but "on", inside the word, doesn't.
        if (app.kind === "extension" && looks.word("extension_category").toLowerCase().startsWith(wanted)) {
            return true
        }
        return [app.title, app.summary, app.category, app.developer].some(text => (text ?? "").toLowerCase().includes(wanted))
    }

    function appNamed(name) {
        return store.apps.find(app => app.name === name)
            ?? store.remoteSearchApps.find(app => app.name === name)
            ?? null
    }

    title: (settings.config.app_store ?? ({})).name ?? "App Store"
    width: looks.value("width")
    height: looks.value("height")
    minimumWidth: 720
    minimumHeight: 480
    color: window.sidebarMode ? "transparent" : looks.color("background")
    visible: true

    // Solid backdrop for the main content pane when the sidebar uses vibrancy blur.
    Rectangle {
        visible: window.sidebarMode
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.left: sidebar.right
        anchors.right: parent.right
        color: window.looks.color("background")
    }

    Toolbar {
        id: toolbar
        visible: !window.sidebarMode
        width: parent.width
        height: visible ? looks.value("toolbar_height") : 0
        looks: window.looks
        currentTab: window.shown.tab ?? ""
        canGoBack: window.history.length > 0
        canGoForward: window.future.length > 0
        updateCount: window.appsWithUpdates.length
        onTabChosen: tab => {
            if (tab === "updates") {
                store.refresh()
            }
            window.show({ tab: tab })
        }
        onBackChosen: window.goBack()
        onForwardChosen: window.goForward()
    }

    // Left sidebar (Discover, Create, Work, Play, Develop, Categories, Installed, Updates).
    Rectangle {
        id: sidebar
        visible: window.sidebarMode
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        width: visible ? 204 : 0
        color: window.looks.color("sidebar_bg")

        Rectangle {
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: 1
            color: window.looks.color("sidebar_border")
        }

        SearchField {
            id: sidebarSearch
            x: 12
            y: 12
            width: parent.width - 24
            looks: window.looks
        }

        Column {
            x: 8
            y: 48
            width: parent.width - 16
            spacing: 2

            component SideItem: Rectangle {
                id: sItem
                property string label: ""
                property string glyph: ""
                property bool selected: false
                property int badgeCount: 0
                signal clicked()

                width: parent.width
                height: 32
                radius: 5
                color: selected ? window.looks.color("sidebar_selection") : (sArea.containsMouse ? Qt.rgba(0.5, 0.5, 0.5, 0.12) : "transparent")

                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.leftMargin: 10
                    anchors.right: sBadge.visible ? sBadge.left : parent.right
                    anchors.rightMargin: 8
                    spacing: 10

                    Text {
                        width: 22
                        horizontalAlignment: Text.AlignHCenter
                        anchors.verticalCenter: parent.verticalCenter
                        font.pixelSize: 16
                        color: sItem.selected ? window.looks.color("accent_color") : window.looks.color("secondary_text_color")
                        text: sItem.glyph
                    }
                    StoreText {
                        anchors.verticalCenter: parent.verticalCenter
                        looks: window.looks
                        kind: "name"
                        color: window.looks.color("text_color")
                        text: sItem.label
                    }
                }

                Rectangle {
                    id: sBadge
                    visible: sItem.badgeCount > 0
                    anchors.right: parent.right
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.max(height, sBadgeText.implicitWidth + 10)
                    height: 17
                    radius: 8.5
                    color: window.looks.color("accent_color")

                    StoreText {
                        id: sBadgeText
                        anchors.centerIn: parent
                        looks: window.looks
                        kind: "small"
                        color: "#ffffff"
                        text: sItem.badgeCount
                    }
                }

                MouseArea {
                    id: sArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: sItem.clicked()
                }
            }

            SideItem {
                label: window.looks.word("discover")
                glyph: "★"
                selected: window.searchText === "" && window.shown.tab === "featured"
                onClicked: window.show({ tab: "featured" })
            }
            SideItem {
                label: window.looks.word("create")
                glyph: "✎"
                selected: window.searchText === "" && window.shown.category === "Graphics & Design"
                onClicked: window.show({ category: "Graphics & Design" })
            }
            SideItem {
                label: window.looks.word("work")
                glyph: "▸"
                selected: window.searchText === "" && window.shown.category === "Productivity"
                onClicked: window.show({ category: "Productivity" })
            }
            SideItem {
                label: window.looks.word("play")
                glyph: "◈"
                selected: window.searchText === "" && window.shown.category === "Games"
                onClicked: window.show({ category: "Games" })
            }
            SideItem {
                label: window.looks.word("develop")
                glyph: "⌘"
                selected: window.searchText === "" && window.shown.category === "Developer Tools"
                onClicked: window.show({ category: "Developer Tools" })
            }
            SideItem {
                label: window.looks.word("categories")
                glyph: "▤"
                selected: window.searchText === "" && window.shown.category === "Utilities"
                onClicked: window.show({ category: "Utilities" })
            }

            Item { width: 1; height: 10 }

            SideItem {
                label: window.looks.word("installed")
                glyph: "◫"
                selected: window.searchText === "" && window.shown.tab === "installed"
                onClicked: window.show({ tab: "installed" })
            }
            SideItem {
                label: window.looks.word("updates")
                glyph: "↻"
                selected: window.searchText === "" && window.shown.tab === "updates"
                badgeCount: window.appsWithUpdates.length
                onClicked: {
                    store.refresh()
                    window.show({ tab: "updates" })
                }
            }
        }

        BackForwardButtons {
            visible: window.history.length > 0 || window.future.length > 0
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 12
            anchors.left: parent.left
            anchors.leftMargin: 12
            looks: window.looks
            canGoBack: window.history.length > 0
            canGoForward: window.future.length > 0
            windowActive: Window.active
            onBackChosen: window.goBack()
            onForwardChosen: window.goForward()
        }
    }

    // When GitHub can't be asked, the installed apps still show; this line says
    // why the others don't.
    StoreText {
        id: notice
        anchors.top: window.sidebarMode ? parent.top : toolbar.bottom
        anchors.left: window.sidebarMode ? sidebar.right : parent.left
        anchors.right: parent.right
        visible: store.problem !== "" && store.apps.length > 0
        height: visible ? implicitHeight : 0
        padding: 6
        horizontalAlignment: Text.AlignHCenter
        looks: window.looks
        kind: "small"
        color: window.looks.color("failure_text_color")
        text: store.problem
    }

    Loader {
        anchors.top: notice.bottom
        anchors.bottom: parent.bottom
        anchors.left: window.sidebarMode ? sidebar.right : parent.left
        anchors.right: parent.right
        // Until the catalog arrives, or when it can't be read, a message stands in for the pages.
        active: store.apps.length > 0
        sourceComponent: {
            if (window.searchText !== "") {
                return searchResults
            }
            if (window.shown.app !== undefined) {
                return appPage
            }
            if (window.shown.category !== undefined) {
                return categoryPage
            }
            return { featured: featuredPage, installed: installedPage, updates: updatesPage }[window.shown.tab]
        }
    }

    Component {
        id: featuredPage

        FeaturedPage {
            looks: window.looks
            apps: store.apps
            heading: window.looks.word("featured_heading")
            extensionsHeading: window.looks.word("featured_extensions_heading")
            onAppChosen: name => window.show({ app: name })
            onCategoryChosen: cat => window.show({ category: cat })
        }
    }

    Component {
        id: categoryPage

        FeaturedPage {
            looks: window.looks
            apps: store.apps.filter(app => app.kind !== "extension" && (app.category || "Utilities") === window.shown.category)
            heading: window.shown.category ?? ""
            extensionsHeading: ""
            isFlatList: true
            onAppChosen: name => window.show({ app: name })
        }
    }

    Component {
        id: searchResults

        FeaturedPage {
            looks: window.looks
            apps: {
                const local = store.apps.filter(app => window.matchesSearch(app))
                const seen = {}
                for (const a of local) seen[a.name] = true
                const remote = store.remoteSearchApps.filter(a => !seen[a.name])
                return local.concat(remote)
            }
            heading: window.looks.word(apps.length > 0 ? "results" : "no_results", { text: window.searchText })
            extensionsHeading: window.looks.word("extensions")
            isFlatList: true
            onAppChosen: name => window.show({ app: name })
        }
    }

    Component {
        id: installedPage

        AppListPage {
            looks: window.looks
            apps: window.installedApps
            heading: window.looks.word("installed")
            extensionsHeading: window.looks.word("extensions")
            emptyText: window.looks.word("nothing_installed")
            removable: true
            onAppChosen: name => window.show({ app: name })
        }
    }

    Component {
        id: updatesPage

        AppListPage {
            looks: window.looks
            apps: window.appsWithUpdates
            heading: {
                const count = window.appsWithUpdates.length
                if (count === 0) {
                    return window.looks.word("no_updates")
                }
                return count === 1 ? window.looks.word("one_update") : window.looks.word("updates_available", { count: count })
            }
            extensionsHeading: window.looks.word("extensions")
            offersUpdateAll: true
            onAppChosen: name => window.show({ app: name })
        }
    }

    Component {
        id: appPage

        AppPage {
            looks: window.looks
            app: window.appNamed(window.shown.app) ?? ({})
        }
    }

    Column {
        anchors.centerIn: parent
        visible: store.apps.length === 0
        spacing: 12

        StoreText {
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(implicitWidth, window.width - 80)
            looks: window.looks
            color: window.looks.color("secondary_text_color")
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: {
                if (store.loading) {
                    return window.looks.word("loading")
                }
                return store.problem !== "" ? store.problem : window.looks.word("nothing_offered")
            }
        }

        StoreText {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: !store.loading && store.problem !== ""
            looks: window.looks
            text: window.looks.word("try_again")
            font.underline: true

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: store.refresh()
            }
        }
    }
}
