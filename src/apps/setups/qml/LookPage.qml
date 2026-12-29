// System font, login screen sync, and Theme Installer for a setup.

import QtQuick

Item {
    id: page

    required property var setup
    required property var window

    readonly property var fontPresets: [
        { name: "", title: page.window.word("font_default", "Theme default") },
        { name: "Inter", title: "Inter" },
        { name: "Noto Sans", title: "Noto Sans" },
        { name: "DejaVu Sans", title: "DejaVu Sans" },
        { name: "Liberation Sans", title: "Liberation Sans" }
    ]

    property string typedFont: ""
    onSetupChanged: typedFont = setup?.font ?? ""

    readonly property var renderingFeature: {
        const list = page.setup?.features ?? []
        for (let i = 0; i < list.length; ++i) {
            if (list[i].name === "font_rendering")
                return list[i]
        }
        return null
    }
    readonly property var renderingChoices: renderingFeature ? renderingFeature.variants : []
    readonly property var clearstemMissing: page.setup?.clearstem_missing ?? []
    readonly property string renderingBlocked: renderingFeature?.variants?.find(v => v.blocked)?.blocked ?? ""

    readonly property string activeDesktop:
        page.window.chosenRuns ? setups.running
        : (page.window.wantedAppearance !== "" ? page.window.wantedAppearance : (page.setup?.name ?? ""))

    Well {
        anchors.fill: parent
        window: page.window

        Flickable {
            anchors.fill: parent
            contentHeight: content.height
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            Column {
                id: content
                width: parent.width
                padding: 18
                spacing: 18

                // --- System Font ---
                Column {
                    width: content.width - 36
                    spacing: 8

                    Text {
                        text: page.window.word("look_font_heading", "System Font")
                        color: page.window.textColor
                        font.family: page.window.fontFamily
                        font.pixelSize: page.window.fontSize
                        font.bold: true
                    }
                    Text {
                        width: parent.width
                        wrapMode: Text.Wrap
                        text: page.window.word("look_font_note",
                            "Override the theme's interface font. Leave blank or choose Theme default to restore the theme's own font.")
                        color: page.window.secondaryColor
                        font.family: page.window.fontFamily
                        font.pixelSize: page.window.smallFontSize
                    }
                    Row {
                        spacing: 8
                        PopupButton {
                            id: presetPicker
                            window: page.window
                            choices: page.fontPresets
                            chosen: page.fontPresets.some(one => one.name === page.typedFont) ? page.typedFont : ""
                            otherwise: page.typedFont
                            onPicked: name => {
                                page.typedFont = name
                                fontInput.text = name
                                setups.run(["font", page.setup.name, name])
                            }
                        }
                        TextField {
                            id: fontInput
                            width: 170
                            window: page.window
                            text: page.typedFont
                            placeholder: page.window.word("font_custom", "Custom family…")
                            input.onTextEdited: page.typedFont = text
                            onAccepted: setups.run(["font", page.setup.name, page.typedFont])
                        }
                        ThemedButton {
                            window: page.window
                            text: page.window.word("apply", "Apply")
                            enabled: !setups.busy && page.typedFont !== (page.setup?.font ?? "")
                            onClicked: setups.run(["font", page.setup.name, page.typedFont])
                        }
                    }

                    Column {
                        width: parent.width
                        topPadding: 8
                        spacing: 6
                        visible: page.renderingFeature !== null

                        Row {
                            spacing: 10
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: page.window.word("look_font_rendering_label", "Font Rendering:")
                                color: page.window.textColor
                                font.family: page.window.fontFamily
                                font.pixelSize: page.window.fontSize
                            }
                            PopupButton {
                                window: page.window
                                choices: page.renderingChoices
                                chosen: page.renderingFeature?.chosen ?? "stock"
                                onPicked: name => setups.pick(page.setup.name, "font_rendering", name)
                            }
                        }
                        Text {
                            width: parent.width
                            wrapMode: Text.Wrap
                            text: page.renderingBlocked !== ""
                                ? page.renderingBlocked
                                : page.clearstemMissing.length > 0
                                    ? page.window.word("look_font_rendering_partial",
                                        "Clearstem FreeType and Cairo libraries are installed. Install optional %1 for GTK4 GPU text compositing.")
                                        .arg(page.clearstemMissing.join(", "))
                                    : page.window.word("look_font_rendering_ready",
                                        "Clearstem libraries are installed. Changes apply after restarting the shell.")
                            color: page.window.secondaryColor
                            font.family: page.window.fontFamily
                            font.pixelSize: page.window.smallFontSize
                        }
                    }
                }

                Rectangle {
                    width: content.width - 36
                    height: 1
                    color: Qt.alpha(page.window.textColor, 0.12)
                }

                // --- Login Screen (SDDM) ---
                Column {
                    width: content.width - 36
                    spacing: 8

                    Text {
                        text: page.window.word("look_login_heading", "Login Screen")
                        color: page.window.textColor
                        font.family: page.window.fontFamily
                        font.pixelSize: page.window.fontSize
                        font.bold: true
                    }
                    Text {
                        width: parent.width
                        wrapMode: Text.Wrap
                        text: page.window.word("look_login_note",
                            "Apply this setup's wallpaper, power icons, and matching SDDM theme to the login screen.")
                        color: page.window.secondaryColor
                        font.family: page.window.fontFamily
                        font.pixelSize: page.window.smallFontSize
                    }
                    ThemedButton {
                        window: page.window
                        text: page.window.word("look_login_apply", "Use This Look on Login Screen")
                        enabled: !setups.busy && page.activeDesktop !== ""
                        onClicked: setups.applyLoginScreen(page.activeDesktop)
                    }
                }

                Rectangle {
                    width: content.width - 36
                    height: 1
                    color: Qt.alpha(page.window.textColor, 0.12)
                }

                // --- Themes ---
                Column {
                    width: content.width - 36
                    spacing: 8

                    Text {
                        text: page.window.word("look_themes_heading", "Themes")
                        color: page.window.textColor
                        font.family: page.window.fontFamily
                        font.pixelSize: page.window.fontSize
                        font.bold: true
                    }
                    Text {
                        width: parent.width
                        wrapMode: Text.Wrap
                        text: page.window.word("look_themes_note",
                            "Open the Theme Installer to build or update themes from installer files.")
                        color: page.window.secondaryColor
                        font.family: page.window.fontFamily
                        font.pixelSize: page.window.smallFontSize
                    }
                    ThemedButton {
                        window: page.window
                        text: page.window.word("more", "Get More Themes…")
                        onClicked: setups.openThemeInstaller()
                    }
                }
            }
        }
    }
}
