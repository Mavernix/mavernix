// An app's or extension's icon: the icon theme's icon of the listing's
// icon_name where the theme has one (Apple's, in a theme imported from an
// installer), else the listing's own icon, else the first of its
// fallback_icon_names the theme has (a system icon for that kind of program),
// else the icon theme's plain program (main.cpp's "theme-icon" provider). A source that can't be read
// gives way to the next.

import QtQuick

Image {
    id: icon

    required property var app

    readonly property string plainIcon: "image://theme-icon/application-x-executable"
    readonly property var sources: [
        (app.icon_name ?? "") !== "" ? "image://theme-icon/if-themed/" + app.icon_name : "",
        (app.icon ?? "") !== "" ? "file://" + app.icon : "",
        ...(app.fallback_icon_names ?? []).map(name => "image://theme-icon/if-themed/" + name),
        plainIcon,
    ].filter(source => source !== "")
    // How many of `sources` failed to load.
    property int failed: 0

    sourceSize: Qt.size(width * 2, height * 2)
    source: sources[Math.min(failed, sources.length - 1)]
    fillMode: Image.PreserveAspectFit

    onAppChanged: failed = 0
    onStatusChanged: {
        if (status === Image.Error && failed < sources.length - 1) {
            failed += 1
        }
    }
}
