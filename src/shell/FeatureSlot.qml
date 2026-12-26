// The place in the shell where one feature's chosen variant runs. It makes the
// object in the variant's file and hands it `given`, the properties the
// feature's variants are promised (docs/features.md); with the feature off,
// nothing is made. A variant whose file has an error is replaced by the
// feature's default one, so a broken variant never costs the feature.

import QtQuick
import Quickshell

Scope {
    id: slot

    required property string feature
    required property var features
    required property var given

    readonly property var item: loader.item
    readonly property string file: features.file(feature)
    readonly property string fallbackFile: features.file(feature, features.found[feature]?.default)

    onFileChanged: load(file)
    Component.onCompleted: load(file)

    function load(wanted) {
        if (loader.source.toString() === wanted) {
            return
        }
        if (wanted === "") {
            loader.source = ""
            return
        }
        loader.setSource(wanted, given)
    }

    Loader {
        id: loader
        onStatusChanged: {
            if (status !== Loader.Error) {
                return
            }
            console.warn("features:", slot.feature + ": the file", source, "has an error (messages above).")
            if (source.toString() !== slot.fallbackFile && slot.fallbackFile !== "") {
                // Not from inside the loader's own signal.
                Qt.callLater(slot.load, slot.fallbackFile)
            }
        }
    }
}
