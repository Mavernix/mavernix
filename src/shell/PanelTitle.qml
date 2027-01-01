// A panel title that opens a menu when pressed: a menu name, an
// application's name, a logo or a status icon. The panel owns the single
// menu window and knows which title is open; while one is, hovering
// another title switches to its menu.

import QtQuick
import QtQuick.Effects
import "ThemeValues.js" as ThemeValues

Item {
    id: title

    required property var panel
    // Its y tells where the panel's top edge is from here.
    required property var itemRow

    // Text and/or a theme picture, with another picture while lit.
    property string text: ""
    property bool bold: false
    property string picture: ""
    property string openPicture: ""
    // A full address used instead of `picture` (icon theme, tray icon).
    property string pictureSource: ""
    property real pictureHeight: 0
    property real pictureScale: 1
    // Use only the picture's shape, painted in the text colour.
    property bool pictureTinted: false
    // Gap between text and picture; the text comes first.
    property real textGap: 0

    // The menu's items, in the form MenuBox.qml describes.
    property var menuItems: []
    // True when a top-level DBusMenu item advertises children-display: "submenu"
    // before its children are populated via AboutToShow.
    property bool hasLazyMenu: false
    // Or a panel of its own, shown where the menu would be, in the menu's
    // box: an item that sets its implicitWidth and implicitHeight. It opens,
    // closes and is switched to by hovering like a menu (docs/extensions.md).
    property Component popover: null
    readonly property bool opensMenu: menuItems.length > 0 || hasLazyMenu || popover !== null
    signal opening()
    signal chosen(int id)
    // Value from 0 to 1.
    signal slid(int id, real value)
    // Pressed without a menu to open.
    signal activated()
    // Up is positive.
    signal scrolled(real notches)

    readonly property bool open: panel.openTitle === title
    readonly property bool hovered: titleArea.containsMouse
    // Set by a title that opened something other than a menu.
    property bool held: false
    // Its menu, open or still fading out, or something else it opened.
    readonly property bool lit: (panel.shownTitle === title && panel.menuShowing) || held

    // Each box reaches half a spacing beyond the title, so neighbours touch.
    property real boxOverhang: itemRow.spacing / 2

    readonly property real dpr: (panel?.devicePixelRatio ?? 0) > 0 ? panel.devicePixelRatio : 1
    function snap(value) { return Math.round(value * dpr) / dpr }

    readonly property bool showsPicture: picture !== "" || pictureSource !== ""
    readonly property bool showsText: text !== ""
    readonly property real textWidth: showsText ? label.implicitWidth : 0
    readonly property real pictureWidth: showsPicture ? image.width : 0
    width: Math.ceil((textWidth + (showsText && showsPicture ? textGap : 0) + pictureWidth) * dpr) / dpr
    height: itemRow.height

    readonly property color inkColor: ThemeValues.color(
        lit ? (panel.looks.title_highlight_text_color ?? panel.looks.text_color)
             : panel.looks.text_color)

    Fill {
        visible: title.lit && title.panel.looks.title_highlight !== undefined
        fill: title.panel.looks.title_highlight ?? ({})
        themeDirectory: title.panel.themeDirectory
        x: -title.boxOverhang
        width: title.width + 2 * title.boxOverhang
        y: -title.itemRow.y
        height: title.panel.height
    }

    Text {
        id: label
        visible: title.showsText
        y: title.snap((parent.height - height) / 2)
        text: title.text
        color: title.inkColor
        font.family: title.panel.font.family
        font.pixelSize: title.panel.font.size
        font.bold: title.bold
    }

    Image {
        id: image
        visible: title.showsPicture
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        source: {
            if (title.pictureSource !== "") {
                return title.pictureSource
            }
            if (title.picture === "") {
                return ""
            }
            const name = (title.lit && title.openPicture !== "") ? title.openPicture : title.picture
            return "file://" + title.panel.themeDirectory + "/" + name
        }
        // A picture from elsewhere is sized as a square, so an icon theme can pick
        // the right drawing; the theme's own pictures keep their aspect ratio and
        // honor an optional pictureScale from [panel.status].
        readonly property bool sized: title.pictureSource !== "" && title.pictureHeight > 0
        height: sized ? title.pictureHeight : Math.round(implicitHeight * title.pictureScale * title.dpr) / title.dpr
        width: sized ? title.pictureHeight : Math.round(implicitWidth * title.pictureScale * title.dpr) / title.dpr
        sourceSize: sized ? Qt.size(title.pictureHeight, title.pictureHeight) : undefined

        // Whitened, then colourised, so soft edges keep their alpha. (A mask would
        // make every pixel fully in or out and leave jagged edges.)
        layer.enabled: title.pictureTinted
        layer.effect: MultiEffect {
            brightness: 1.0
            colorization: 1.0
            colorizationColor: title.inkColor
        }
    }

    MouseArea {
        id: titleArea
        x: -title.boxOverhang
        width: title.width + 2 * title.boxOverhang
        y: -title.itemRow.y
        height: title.panel.height
        hoverEnabled: true

        onPressed: {
            if (title.opensMenu) {
                title.panel.toggleMenu(title)
            } else {
                title.activated()
            }
        }
        onEntered: {
            if (title.panel.openTitle !== null && !title.open && title.opensMenu) {
                title.panel.openMenu(title)
            }
        }
        // The pointer stays here while pressed, even over the menu.
        onPositionChanged: mouse => {
            if (pressed) {
                title.panel.dragTo?.(mapToItem(null, mouse.x, mouse.y))
            }
        }
        onReleased: mouse => title.panel.releaseAt?.(mapToItem(null, mouse.x, mouse.y))
        // One notch of an ordinary wheel is 120 of Qt's units.
        onWheel: wheel => title.scrolled(wheel.angleDelta.y / 120)
    }

    // The panel's list of titles, for moving between menus by key.
    Component.onCompleted: panel.registerTitle?.(title)
    Component.onDestruction: panel.forgetTitle?.(title)
}
