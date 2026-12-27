// The button at the menu bar's outer end while it hangs over a full-screen
// window, whose own buttons are out of sight: two arrows pointing at each
// other. It takes the window out of full screen.

import QtQuick
import QtQuick.Shapes
import "ThemeValues.js" as ThemeValues

Item {
    id: button

    required property var bar
    // The window (a Toplevel).
    required property var application

    readonly property color ink: ThemeValues.color(area.containsMouse
        ? (bar.looks.title_highlight_text_color ?? bar.looks.text_color) : bar.looks.text_color)

    width: 28

    Fill {
        anchors.fill: parent
        visible: area.containsMouse && button.bar.looks.title_highlight !== undefined
        fill: button.bar.looks.title_highlight ?? ({})
        themeDirectory: button.bar.themeDirectory
    }

    component Arrow: Shape {
        scale: 1.25
        width: 12
        height: 12
        anchors.centerIn: parent
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeWidth: -1
            fillColor: button.ink
            startX: 5.4; startY: 6.6
            PathLine { x: 5.4; y: 11 }
            PathLine { x: 3.9; y: 9.5 }
            PathLine { x: 1.6; y: 11.8 }
            PathLine { x: 0.2; y: 10.4 }
            PathLine { x: 2.5; y: 8.1 }
            PathLine { x: 1; y: 6.6 }
        }
    }
    Arrow {}
    Arrow {
        rotation: 180
    }

    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        onClicked: button.application.fullscreen = false
    }
}
