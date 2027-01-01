// The Featured, Category, and Search pages:
// - Featured shows a source filter bar, curated Featured picks, and App Store
//   category rows with "See All ›" links.
// - Category and Search views use a virtualized GridView so thousands of
//   distro/Flatpak/AUR packages scroll smoothly.

import QtQuick
import "../../../shell" as Shell

Item {
    id: page

    required property var looks
    required property var apps
    required property string heading
    required property string extensionsHeading
    property bool isFlatList: false

    signal appChosen(string name)
    signal categoryChosen(string category)

    property string sourceFilter: "All"

    readonly property var availableSources: {
        const set = {}
        const list = ["All"]
        for (const app of apps) {
            const label = app.source_label || "Mavernix"
            if (!set[label]) {
                set[label] = true
                list.push(label)
            }
        }
        return list
    }

    readonly property var filteredApps: sourceFilter === "All"
        ? apps
        : apps.filter(app => (app.source_label || "Mavernix") === sourceFilter)

    readonly property var programs: filteredApps.filter(app => app.kind !== "extension")
    readonly property var extensions: filteredApps.filter(app => app.kind === "extension")

    readonly property var featuredPicks: {
        const mavernix = programs.filter(a => (a.source || "mavernix") === "mavernix")
        const withShots = programs.filter(a => (a.source || "mavernix") !== "mavernix"
            && (a.screenshots?.length ?? 0) > 0 && (a.icon ?? "") !== "")
        const rest = programs.filter(a => (a.source || "mavernix") !== "mavernix"
            && !((a.screenshots?.length ?? 0) > 0 && (a.icon ?? "") !== ""))
        return mavernix.concat(withShots.slice(0, 12)).concat(rest.slice(0, Math.max(0, 12 - mavernix.length - withShots.length))).slice(0, 15)
    }

    readonly property var categoryOrder: [
        "Developer Tools",
        "Graphics & Design",
        "Productivity",
        "Video & Audio",
        "Internet",
        "Games",
        "Education",
        "Utilities",
    ]

    readonly property var categorySections: {
        if (isFlatList) {
            return []
        }
        const buckets = {}
        for (const cat of categoryOrder) {
            buckets[cat] = []
        }
        for (const app of programs) {
            const cat = app.category || "Utilities"
            if (!buckets[cat]) {
                buckets[cat] = []
            }
            buckets[cat].push(app)
        }
        const out = []
        for (const cat of Object.keys(buckets)) {
            if (buckets[cat].length > 0) {
                out.push({ name: cat, total: buckets[cat].length, items: buckets[cat].slice(0, 6) })
            }
        }
        return out
    }

    readonly property real margin: looks.value("side_margin")

    // Source filter bar (when more than 1 source exists).
    Row {
        id: filterBar
        visible: page.availableSources.length > 2
        x: page.margin
        y: page.margin
        height: visible ? 26 : 0
        spacing: 6

        Repeater {
            model: page.availableSources

            Item {
                required property string modelData
                readonly property bool active: page.sourceFilter === modelData
                width: filterLabel.implicitWidth + 18
                height: 24

                Shell.Fill {
                    anchors.fill: parent
                    themeDirectory: page.looks.themeDirectory
                    fill: parent.active
                        ? page.looks.value("button_confirm")
                        : page.looks.value("button")
                }

                StoreText {
                    id: filterLabel
                    anchors.centerIn: parent
                    looks: page.looks
                    kind: "small"
                    color: parent.active
                        ? page.looks.color("button_confirm_text_color")
                        : page.looks.color("button_text_color")
                    text: modelData
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: page.sourceFilter = modelData
                }
            }
        }
    }

    // Virtualized GridView for Category & Search results (handles thousands of apps).
    GridView {
        id: flatGrid
        visible: page.isFlatList
        anchors {
            top: filterBar.bottom
            topMargin: filterBar.visible ? 12 : page.margin
            left: parent.left
            right: parent.right
            bottom: parent.bottom
            leftMargin: page.margin
            rightMargin: page.margin
        }
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        cellWidth: page.looks.value("tile_width") + 8
        cellHeight: page.looks.value("tile_height") + 8

        header: SectionHeading {
            width: flatGrid.width
            looks: page.looks
            text: page.heading
        }

        model: page.isFlatList ? page.filteredApps : []

        delegate: Item {
            required property var modelData
            width: flatGrid.cellWidth
            height: flatGrid.cellHeight

            AppTile {
                looks: page.looks
                app: modelData
                onChosen: page.appChosen(modelData.name)
            }
        }
    }

    // Curated Featured + Category Sections view.
    readonly property bool isSidebarLayout: page.looks.value("layout") === "sidebar"
    readonly property bool showQuickLinks: !page.isSidebarLayout && !page.isFlatList && page.categorySections.length > 0

    Flickable {
        id: featuredFlick
        visible: !page.isFlatList
        anchors {
            top: filterBar.bottom
            topMargin: filterBar.visible ? 12 : page.margin
            left: parent.left
            right: quickLinks.visible ? quickLinks.left : parent.right
            rightMargin: quickLinks.visible ? 12 : 0
            bottom: parent.bottom
        }
        contentHeight: content.height + page.margin
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        TrackpadScroll {}

        component TileGrid: Flow {
            required property var tiles
            width: parent.width
            spacing: 8

            Repeater {
                model: parent.tiles

                AppTile {
                    required property var modelData
                    looks: page.looks
                    app: modelData
                    onChosen: page.appChosen(modelData.name)
                }
            }
        }

        Column {
            id: content
            x: page.margin
            width: page.width - (quickLinks.visible ? quickLinks.width + 12 : 0) - 2 * x
            spacing: 18

            // Discover hero banner card.
            Rectangle {
                visible: page.isSidebarLayout && page.featuredPicks.length > 0
                width: parent.width
                height: 168
                radius: 10
                border.width: 1
                border.color: page.looks.color("card_border")
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: "#2b4f8c" }
                    GradientStop { position: 0.55; color: "#4c3f8a" }
                    GradientStop { position: 1.0; color: "#7c4789" }
                }

                readonly property var heroApp: page.featuredPicks.length > 0 ? page.featuredPicks[0] : null

                AppIcon {
                    visible: parent.heroApp !== null
                    anchors.right: parent.right
                    anchors.rightMargin: 36
                    anchors.verticalCenter: parent.verticalCenter
                    width: 104
                    height: 104
                    app: parent.heroApp ?? ({})
                }

                Column {
                    anchors.left: parent.left
                    anchors.leftMargin: 28
                    anchors.right: parent.right
                    anchors.rightMargin: 170
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 6

                    StoreText {
                        looks: page.looks
                        kind: "small"
                        color: "#ffffffb8"
                        text: "FEATURED"
                    }
                    Text {
                        width: parent.width
                        color: "#ffffff"
                        font.family: page.looks.font("heading").family
                        font.pixelSize: 22
                        font.bold: true
                        elide: Text.ElideRight
                        text: parent.parent.heroApp ? parent.parent.heroApp.title : ""
                    }
                    Text {
                        width: parent.width
                        color: "#ffffffcc"
                        font.family: page.looks.font("text").family
                        font.pixelSize: 13
                        maximumLineCount: 2
                        wrapMode: Text.WordWrap
                        elide: Text.ElideRight
                        text: parent.parent.heroApp ? (parent.parent.heroApp.summary || "") : ""
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        if (parent.heroApp) {
                            page.appChosen(parent.heroApp.name)
                        }
                    }
                }
            }

            SectionHeading {
                width: parent.width
                looks: page.looks
                text: page.heading
            }

            TileGrid {
                visible: page.featuredPicks.length > 0
                tiles: page.featuredPicks
            }

            Repeater {
                model: page.categorySections

                Column {
                    required property var modelData
                    width: content.width
                    spacing: 12

                    SectionHeading {
                        width: parent.width
                        looks: page.looks
                        text: modelData.name

                        StoreText {
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            visible: modelData.total > 6
                            looks: page.looks
                            kind: "small"
                            color: page.looks.color("secondary_text_color")
                            text: "See All (" + modelData.total + ") ›"
                            font.underline: seeAllArea.containsMouse

                            MouseArea {
                                id: seeAllArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: page.categoryChosen(modelData.name)
                            }
                        }
                    }

                    TileGrid {
                        tiles: modelData.items
                    }
                }
            }

            SectionHeading {
                visible: page.extensions.length > 0
                width: parent.width
                looks: page.looks
                text: page.extensionsHeading
            }

            TileGrid {
                visible: page.extensions.length > 0
                tiles: page.extensions
            }
        }
    }

    // Classic right-hand Quick Links / Categories sidebar.
    Rectangle {
        id: quickLinks
        visible: page.showQuickLinks
        anchors {
            top: filterBar.bottom
            topMargin: filterBar.visible ? 12 : page.margin
            right: parent.right
            rightMargin: page.margin
        }
        width: visible ? 184 : 0
        height: qlCol.implicitHeight + 20
        radius: 6
        color: page.looks.color("card_bg")
        border.width: 1
        border.color: page.looks.color("card_border")

        Column {
            id: qlCol
            x: 12
            y: 10
            width: parent.width - 24
            spacing: 6

            StoreText {
                width: parent.width
                looks: page.looks
                kind: "name"
                text: page.looks.word("quick_links")
            }

            Rectangle {
                width: parent.width
                height: 1
                color: page.looks.color("separator_color")
            }

            Repeater {
                model: page.categorySections

                StoreText {
                    required property var modelData
                    width: parent.width
                    looks: page.looks
                    kind: "small"
                    color: page.looks.color("text_color")
                    font.underline: qlArea.containsMouse
                    text: modelData.name + " (" + modelData.total + ")"

                    MouseArea {
                        id: qlArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: page.categoryChosen(modelData.name)
                    }
                }
            }
        }
    }
}
