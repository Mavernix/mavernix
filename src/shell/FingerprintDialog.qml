// Compact authentication prompt with optional fingerprint support.
// Uses the theme's dialog/window palette and optional `images/dialog/fingerprint.png`
// picture. Wording comes from [strings] (e.g. `fingerprint`) and [authentication],
// with neutral defaults so any user or setup can supply custom text.

import QtQuick
import QtQuick.Effects
import Quickshell
import Quickshell.Wayland
import "ThemeValues.js" as ThemeValues

PanelWindow {
    id: overlay

    required property var settings

    IconSource {
        id: themeIcons
    }

    readonly property var theme: settings.theme ?? ({})
    readonly property var frame: theme.window ?? ({ frame: { corner_radius: 10 } })
    readonly property var fonts: theme.fonts ?? ({ interface: { family: "sans-serif", size: 13 } })
    readonly property var words: settings.config.authentication ?? ({})
    readonly property string fingerprintWord: settings.config.strings?.fingerprint ?? "Fingerprint"
    readonly property string themeDirectory: settings.theme_directory ?? ""
    readonly property bool isDark: (theme.appearance ?? "") === "dark"
        || (theme.dialog?.background !== undefined && isDarkHex(theme.dialog.background))

    function isDarkHex(hex) {
        if (typeof hex !== "string" || hex.length < 7 || hex[0] !== "#") {
            return false
        }
        const r = parseInt(hex.substr(1, 2), 16)
        const g = parseInt(hex.substr(3, 2), 16)
        const b = parseInt(hex.substr(5, 2), 16)
        return (0.299 * r + 0.587 * g + 0.114 * b) < 128
    }

    // Active prompt request or null while hidden:
    //   {
    //     title, text, badgeIcon,
    //     button, usePasswordButton, cancel, placeholder,
    //     secret, isError, infoText,
    //     fingerprintAvailable, waitingForResponse,
    //     agreed(typed), cancelled()
    //   }
    property var request: null
    property bool passwordMode: false
    property bool waitingForSubmit: false
    property string bufferedPassword: ""

    readonly property string fingerprintPicture: {
        const rel = theme.dialog?.icons?.fingerprint ?? ""
        if (rel !== "" && themeDirectory !== "") {
            return "file://" + themeDirectory + "/" + rel
        }
        if (themeDirectory !== "") {
            return "file://" + themeDirectory + "/images/dialog/fingerprint.png"
        }
        return ""
    }
    readonly property bool showFingerprintBadge: (request?.fingerprintAvailable ?? false)
        && (theme.dialog?.show_fingerprint_icon ?? true)

    function open(newRequest) {
        bufferedPassword = ""
        waitingForSubmit = false
        passwordField.text = ""
        request = newRequest
        passwordMode = !(newRequest.fingerprintAvailable ?? false)
        if (passwordMode) {
            focusPasswordTimer.restart()
        }
    }

    function updateRequest(patch) {
        if (request === null) {
            return
        }
        const next = Object.assign({}, request, patch)
        request = next
        if (patch.isError) {
            passwordMode = true
            waitingForSubmit = false
            bufferedPassword = ""
            passwordField.text = ""
            triggerShake()
            focusPasswordTimer.restart()
        }
        if (waitingForSubmit && !(next.waitingForResponse ?? false)) {
            const secret = bufferedPassword
            bufferedPassword = ""
            waitingForSubmit = false
            if (next.agreed !== undefined) {
                next.agreed(secret)
            }
        }
    }

    function switchToPassword() {
        passwordMode = true
        focusPasswordTimer.restart()
    }

    function submit() {
        if (request === null) {
            return
        }
        if (!passwordMode) {
            switchToPassword()
            return
        }
        const typed = passwordField.text
        if (typed === "" && (request.secret ?? true)) {
            triggerShake()
            focusPasswordTimer.restart()
            return
        }
        if (request.waitingForResponse ?? false) {
            bufferedPassword = typed
            waitingForSubmit = true
            return
        }
        const answered = request
        passwordField.text = ""
        bufferedPassword = ""
        waitingForSubmit = false
        if (answered.agreed !== undefined) {
            answered.agreed(typed)
        }
    }

    function cancel() {
        const answered = request
        passwordField.text = ""
        bufferedPassword = ""
        waitingForSubmit = false
        request = null
        if (answered !== null && answered.cancelled !== undefined) {
            answered.cancelled()
        }
    }

    function dismiss() {
        passwordField.text = ""
        bufferedPassword = ""
        waitingForSubmit = false
        request = null
    }

    function triggerShake() {
        shakeAnim.restart()
    }

    Timer {
        id: focusPasswordTimer
        interval: 20
        onTriggered: {
            if (overlay.visible && overlay.passwordMode) {
                passwordField.forceActiveFocus()
            }
        }
    }

    visible: request !== null && keepShown.canShow
    KeepShown {
        id: keepShown
        target: overlay
    }

    anchors {
        left: true
        right: true
        top: true
        bottom: true
    }
    exclusionMode: ExclusionMode.Ignore
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: WlrKeyboardFocus.Exclusive
    color: "transparent"

    readonly property real panelHeight: theme.panel?.height ?? 0
    readonly property string fontFamily: fonts.dialog_title?.family ?? fonts.interface?.family ?? "sans-serif"
    readonly property int baseFontSize: fonts.interface?.size ?? 13

    readonly property color cardColor: isDark
        ? Qt.rgba(0.24, 0.24, 0.26, 0.94)
        : Qt.rgba(0.95, 0.95, 0.96, 0.96)
    readonly property color outerBorderColor: isDark
        ? Qt.rgba(0, 0, 0, 0.55)
        : Qt.rgba(0, 0, 0, 0.22)
    readonly property color innerRimColor: isDark
        ? Qt.rgba(1, 1, 1, 0.22)
        : Qt.rgba(1, 1, 1, 0.72)
    readonly property color primaryTextColor: isDark ? "#f5f5f7" : "#1d1d1f"
    readonly property color secondaryTextColor: isDark ? "#e5e5e7" : "#3a3a3c"
    readonly property color errorTextColor: isDark ? "#ff6961" : "#c92a2a"
    readonly property color primaryBtnColor: isDark ? "#0a84ff" : "#007aff"
    readonly property color primaryBtnPressedColor: isDark ? "#0064cc" : "#0060cc"
    readonly property color secondaryBtnColor: isDark
        ? Qt.rgba(0.56, 0.56, 0.58, 0.85)
        : Qt.rgba(0.84, 0.84, 0.86, 0.95)
    readonly property color secondaryBtnPressedColor: isDark
        ? Qt.rgba(0.46, 0.46, 0.48, 0.9)
        : Qt.rgba(0.76, 0.76, 0.78, 0.98)
    readonly property color secondaryBtnTextColor: isDark ? "#ffffff" : "#1d1d1f"
    readonly property real cardRadius: Math.max(5, Math.min(12, frame.frame?.corner_radius ?? 10))

    Item {
        id: card

        property real shakeOffset: 0

        width: 264
        height: contentColumn.implicitHeight + 44
        x: Math.floor((overlay.width - width) / 2 + shakeOffset)
        y: Math.round(overlay.panelHeight + (overlay.height - overlay.panelHeight - height) * 0.28)

        focus: true
        Keys.onReturnPressed: overlay.submit()
        Keys.onEnterPressed: overlay.submit()
        Keys.onEscapePressed: overlay.cancel()

        SequentialAnimation {
            id: shakeAnim
            NumberAnimation { target: card; property: "shakeOffset"; to: -10; duration: 45 }
            NumberAnimation { target: card; property: "shakeOffset"; to: 10; duration: 70 }
            NumberAnimation { target: card; property: "shakeOffset"; to: -7; duration: 60 }
            NumberAnimation { target: card; property: "shakeOffset"; to: 7; duration: 55 }
            NumberAnimation { target: card; property: "shakeOffset"; to: -3; duration: 45 }
            NumberAnimation { target: card; property: "shakeOffset"; to: 0; duration: 40 }
        }

        RectangularShadow {
            anchors.fill: parent
            radius: overlay.cardRadius
            color: Qt.rgba(0, 0, 0, overlay.isDark ? 0.58 : 0.34)
            blur: 32
            spread: 1
            offset: Qt.vector2d(0, 12)
        }

        Rectangle {
            anchors.fill: parent
            radius: overlay.cardRadius
            color: overlay.cardColor
            border.width: 1
            border.color: overlay.outerBorderColor
        }

        Rectangle {
            anchors.fill: parent
            anchors.margins: 1
            radius: Math.max(0, overlay.cardRadius - 1)
            color: "transparent"
            border.width: 1
            border.color: overlay.innerRimColor
        }

        Column {
            id: contentColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.topMargin: 22
            anchors.leftMargin: 18
            anchors.rightMargin: 18
            spacing: 0

            Item {
                visible: overlay.showFingerprintBadge
                width: 68
                height: 68
                anchors.horizontalCenter: parent.horizontalCenter

                Image {
                    id: extractedBadge
                    anchors.centerIn: parent
                    width: 64
                    height: 64
                    sourceSize: Qt.size(128, 128)
                    smooth: true
                    mipmap: true
                    source: overlay.fingerprintPicture
                    visible: status === Image.Ready
                }

                Canvas {
                    id: fallbackBadge
                    anchors.centerIn: parent
                    width: 64
                    height: 64
                    visible: extractedBadge.status !== Image.Ready
                    onPaint: {
                        const ctx = getContext("2d")
                        ctx.reset()
                        const cx = width / 2
                        const cy = height / 2
                        const r = 29

                        ctx.save()
                        ctx.beginPath()
                        ctx.arc(cx, cy + 0.5, r, 0, Math.PI * 2)
                        ctx.fillStyle = "rgba(0,0,0,0.16)"
                        ctx.fill()
                        ctx.beginPath()
                        ctx.arc(cx, cy, r, 0, Math.PI * 2)
                        ctx.fillStyle = "#f7f7f9"
                        ctx.fill()
                        ctx.lineWidth = 1
                        ctx.strokeStyle = "rgba(0,0,0,0.12)"
                        ctx.stroke()
                        ctx.restore()

                        ctx.save()
                        ctx.beginPath()
                        ctx.arc(cx, cy, r - 4, 0, Math.PI * 2)
                        ctx.clip()

                        ctx.strokeStyle = "#e6196b"
                        ctx.lineWidth = 2.0
                        ctx.lineCap = "round"

                        const rings = [
                            { rx: 3.5, ry: 5.5, segs: [[0.4, 2.7], [3.6, 5.7]] },
                            { rx: 7.5, ry: 10.5, segs: [[0.2, 2.0], [2.4, 4.1], [4.5, 6.0]] },
                            { rx: 11.5, ry: 15.0, segs: [[0.5, 2.4], [2.8, 4.6], [5.0, 6.5]] },
                            { rx: 15.5, ry: 19.5, segs: [[0.1, 1.7], [2.2, 3.8], [4.2, 5.5], [5.8, 6.3]] },
                            { rx: 19.5, ry: 23.5, segs: [[0.6, 2.2], [2.7, 4.2], [4.7, 5.9]] },
                            { rx: 23.5, ry: 27.5, segs: [[1.0, 2.5], [3.1, 4.7], [5.1, 6.2]] },
                        ]
                        for (let i = 0; i < rings.length; i++) {
                            const ring = rings[i]
                            for (let j = 0; j < ring.segs.length; j++) {
                                const seg = ring.segs[j]
                                ctx.beginPath()
                                ctx.save()
                                ctx.translate(cx, cy + 2.5)
                                ctx.scale(ring.rx, ring.ry)
                                ctx.arc(0, 0, 1, seg[0], seg[1])
                                ctx.restore()
                                ctx.stroke()
                            }
                        }
                        ctx.restore()
                    }
                }

                Rectangle {
                    visible: badgeImage.status === Image.Ready || overlay.isTerminalAuth
                    width: 26
                    height: 26
                    radius: 5
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    color: overlay.isTerminalAuth ? "#1c1c1e" : "transparent"
                    border.width: overlay.isTerminalAuth ? 1 : 0
                    border.color: Qt.rgba(1, 1, 1, 0.28)

                    Image {
                        id: badgeImage
                        anchors.fill: parent
                        sourceSize: Qt.size(52, 52)
                        smooth: true
                        mipmap: true
                        visible: !overlay.isTerminalAuth && status === Image.Ready
                        source: {
                            const name = overlay.request?.badgeIcon ?? ""
                            if (name === "" || name === "dialog-password") {
                                return ""
                            }
                            return themeIcons.find(name)
                        }
                    }

                    Text {
                        visible: overlay.isTerminalAuth
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.leftMargin: 3
                        anchors.topMargin: 2
                        text: ">_"
                        color: "#30d158"
                        font.family: "monospace"
                        font.pixelSize: 8
                        font.bold: true
                    }
                }
            }

            Item {
                visible: overlay.showFingerprintBadge
                width: 1
                height: 14
            }

            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: overlay.request?.title ?? ""
                color: overlay.primaryTextColor
                font.family: overlay.fontFamily
                font.pixelSize: overlay.baseFontSize + 1
                font.bold: true
                lineHeightMode: Text.ProportionalHeight
                lineHeight: 1.2
            }

            Item { width: 1; height: 6 }

            Text {
                width: parent.width
                visible: text !== ""
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: overlay.request?.text ?? ""
                color: (overlay.request?.isError ?? false) ? overlay.errorTextColor : overlay.secondaryTextColor
                font.family: overlay.fontFamily
                font.pixelSize: Math.max(11, overlay.baseFontSize - 1)
                font.bold: true
                lineHeightMode: Text.ProportionalHeight
                lineHeight: 1.25
            }

            Item {
                width: 1
                height: (overlay.request?.text ?? "") !== "" ? 12 : 4
            }

            Text {
                width: parent.width
                visible: text !== ""
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: {
                    if (overlay.waitingForSubmit) {
                        return overlay.words.checking_password ?? "Checking password…"
                    }
                    if (!overlay.passwordMode && (overlay.request?.fingerprintAvailable ?? false)) {
                        return overlay.words.fingerprint_hint
                            ?? (overlay.fingerprintWord + " or enter your password to allow this.")
                    }
                    return overlay.request?.infoText ?? ""
                }
                color: overlay.secondaryTextColor
                font.family: overlay.fontFamily
                font.pixelSize: Math.max(11, overlay.baseFontSize - 1)
                font.bold: true
                lineHeightMode: Text.ProportionalHeight
                lineHeight: 1.25
            }

            Item {
                visible: overlay.passwordMode || (!overlay.passwordMode && (overlay.request?.fingerprintAvailable ?? false))
                width: 1
                height: 14
            }

            Rectangle {
                id: fieldContainer
                visible: overlay.passwordMode
                width: parent.width
                height: 28
                radius: 6
                color: overlay.isDark ? Qt.rgba(0.11, 0.11, 0.12, 0.9) : "#ffffff"
                border.width: passwordField.activeFocus ? 2 : 1
                border.color: passwordField.activeFocus
                    ? overlay.primaryBtnColor
                    : (overlay.isDark ? Qt.rgba(1, 1, 1, 0.22) : Qt.rgba(0, 0, 0, 0.25))

                Text {
                    visible: passwordField.text === ""
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.leftMargin: 9
                    text: overlay.request?.placeholder ?? "Password"
                    color: overlay.isDark ? Qt.rgba(1, 1, 1, 0.42) : Qt.rgba(0, 0, 0, 0.42)
                    font: passwordField.font
                }

                TextInput {
                    id: passwordField
                    anchors.fill: parent
                    anchors.leftMargin: 9
                    anchors.rightMargin: 9
                    verticalAlignment: TextInput.AlignVCenter
                    clip: true
                    echoMode: (overlay.request?.secret ?? true) ? TextInput.Password : TextInput.Normal
                    passwordMaskDelay: 0
                    color: overlay.primaryTextColor
                    font.family: overlay.fontFamily
                    font.pixelSize: overlay.baseFontSize
                    enabled: !overlay.waitingForSubmit
                    onAccepted: overlay.submit()
                    Keys.onEscapePressed: overlay.cancel()
                }
            }

            Item {
                visible: overlay.passwordMode
                width: 1
                height: 12
            }

            Column {
                width: parent.width
                spacing: 8

                Rectangle {
                    width: parent.width
                    height: 28
                    radius: 6
                    color: primaryArea.pressed && primaryArea.containsMouse
                        ? overlay.primaryBtnPressedColor
                        : overlay.primaryBtnColor
                    opacity: overlay.waitingForSubmit ? 0.65 : 1.0

                    Text {
                        anchors.centerIn: parent
                        text: overlay.passwordMode
                            ? (overlay.request?.button ?? "OK")
                            : (overlay.request?.usePasswordButton ?? "Use Password…")
                        color: "#ffffff"
                        font.family: overlay.fontFamily
                        font.pixelSize: overlay.baseFontSize
                        font.bold: true
                    }

                    MouseArea {
                        id: primaryArea
                        anchors.fill: parent
                        enabled: !overlay.waitingForSubmit
                        onClicked: overlay.submit()
                    }
                }

                Rectangle {
                    width: parent.width
                    height: 28
                    radius: 6
                    color: cancelArea.pressed && cancelArea.containsMouse
                        ? overlay.secondaryBtnPressedColor
                        : overlay.secondaryBtnColor

                    Text {
                        anchors.centerIn: parent
                        text: overlay.request?.cancel ?? "Cancel"
                        color: overlay.secondaryBtnTextColor
                        font.family: overlay.fontFamily
                        font.pixelSize: overlay.baseFontSize
                        font.bold: true
                    }

                    MouseArea {
                        id: cancelArea
                        anchors.fill: parent
                        onClicked: overlay.cancel()
                    }
                }
            }
        }
    }

    readonly property bool isTerminalAuth: {
        const title = (overlay.request?.title ?? "").toLowerCase()
        const text = (overlay.request?.text ?? "").toLowerCase()
        const badge = (overlay.request?.badgeIcon ?? "").toLowerCase()
        return title.includes("sudo") || title.includes("pkexec")
            || text.includes("command") || text.includes("administrator")
            || badge.includes("terminal") || badge === "" || badge === "dialog-password"
    }
}
