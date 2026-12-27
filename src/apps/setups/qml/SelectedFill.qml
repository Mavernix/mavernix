// Behind the marked line of a list ([controls.selected_item]).

import QtQuick
import "../../../shell" as Shell

Shell.Fill {
    required property var window

    themeDirectory: window.themeDirectory
    fill: {
        const colors = window.controls.selected_item?.fill
        return colors === undefined ? { color: window.controls.highlight_color ?? "#3a6ea5" }
            : colors.length > 1 ? { gradient: colors } : { color: colors[0] }
    }
}
