// Which variant of each feature holds: docs/features.md. The session finds the
// features (src/session/features.py, `settings.features`); what the user picks
// is an ordinary setting, followed here while the shell runs. This is the one
// place that decides: a part asks for its own variant, never for a theme or
// a setup.

import QtQuick
import Quickshell

Scope {
    id: features

    required property var settings
    required property var userChoices

    readonly property var found: settings.features ?? ({})

    // The name of the variant that holds, "" if the settings match none.
    function variant(name) {
        const feature = found[name]
        if (feature === undefined) {
            return ""
        }
        const variants = feature.variants
        for (const key in variants) {
            const wanted = variants[key].set
            if (wanted !== undefined && Object.keys(wanted).every(table => Object.keys(wanted[table]).every(
                    entry => JSON.stringify(userChoices.value(table, entry)) === JSON.stringify(wanted[table][entry])))) {
                return key
            }
        }
        const chosen = userChoices.value("features", name)
        return variants[chosen] !== undefined && variants[chosen].set === undefined ? chosen : feature.default
    }

    function isOff(name) {
        return found[name]?.variants[variant(name)]?.off ?? false
    }

    // The QML file of the variant that holds, or of `wanted`; "" for none.
    function file(name, wanted) {
        const path = found[name]?.variants[wanted ?? variant(name)]?.file
        return path !== undefined ? "file://" + path : ""
    }

    function broughtBy(kind) {
        const names = []
        for (const name in found) {
            if (isOff(name)) {
                names.push(...(found[name].brings[kind] ?? []))
            }
        }
        return names
    }
    // Panel items and shell actions that belong to a feature that is off.
    readonly property var missingPanelItems: broughtBy("panel_items")
    readonly property var missingActions: broughtBy("actions")
}
