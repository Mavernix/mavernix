import QtQuick
import QtQuick.Effects
import SddmComponents 2.0

Item {
    id: root
    width: 1280
    height: 800

    readonly property bool isSeaLion: (config.look ? String(config.look) : "mojave") === "sea-lion"
    readonly property string bgPath: config.background ? String(config.background) : ""
    readonly property real bgBlur: config.blur !== undefined ? Number(config.blur) : 0.0
    readonly property string fontFamily: config.fontFamily ? String(config.fontFamily) : "Sans"
    readonly property string clockFormat: config.clockFormat ? String(config.clockFormat) : (isSeaLion ? "ddd HH:mm" : "ddd h:mm AP")

    property int userIndex: Math.max(0, userModel.lastIndex)
    property int sessionIndex: Math.max(0, sessionModel.lastIndex)
    property string errorText: ""
    property int wrongTries: 0

    function currentUserName() {
        const idx = userModel.index(userIndex, 0)
        return userModel.data(idx, Qt.UserRole + 1) || ""
    }

    function currentUserRealName() {
        const idx = userModel.index(userIndex, 0)
        return userModel.data(idx, Qt.UserRole + 2) || currentUserName()
    }

    function currentUserIcon() {
        const idx = userModel.index(userIndex, 0)
        return userModel.data(idx, Qt.UserRole + 4) || ""
    }

    function currentSessionName() {
        const idx = sessionModel.index(sessionIndex, 0)
        return sessionModel.data(idx, Qt.UserRole + 4) || sessionModel.data(idx, Qt.DisplayRole) || "Session"
    }

    function attemptLogin() {
        if (passwordInput.text === "")
            return
        errorText = ""
        sddm.login(currentUserName(), passwordInput.text, sessionIndex)
    }

    Connections {
        target: sddm
        function onLoginFailed() {
            passwordInput.text = ""
            root.errorText = "Wrong password"
            root.wrongTries += 1
        }
    }

    // Backdrop: optional wallpaper with soft Mojave blur, or clean dusk gradient.
    Item {
        id: backdropSource
        anchors.fill: parent
        visible: root.bgBlur <= 0
        layer.enabled: root.bgBlur > 0

        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0.0; color: root.isSeaLion ? "#4f5157" : "#1c2838" }
                GradientStop { position: 0.55; color: root.isSeaLion ? "#3f4146" : "#3d3345" }
                GradientStop { position: 1.0; color: root.isSeaLion ? "#313338" : "#7a5343" }
            }
        }

        Image {
            anchors.fill: parent
            visible: root.bgPath !== ""
            source: root.bgPath !== "" ? (root.bgPath.startsWith("/") ? "file://" + root.bgPath : root.bgPath) : ""
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
        }
    }

    MultiEffect {
        anchors.fill: parent
        visible: root.bgBlur > 0
        source: backdropSource
        blurEnabled: true
        blur: root.bgBlur
        blurMax: 64
        autoPaddingEnabled: false
    }

    Rectangle {
        anchors.fill: parent
        color: "#24000000"
    }

    // Top-right session pill + clock
    Row {
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.topMargin: 10
        anchors.rightMargin: 20
        spacing: 14

        Rectangle {
            visible: sessionModel.count > 1
            height: 22
            width: sessionLabel.implicitWidth + 16
            radius: 11
            color: sessionMouse.containsMouse ? "#38ffffff" : "#22ffffff"
            anchors.verticalCenter: parent.verticalCenter

            Text {
                id: sessionLabel
                anchors.centerIn: parent
                text: root.currentSessionName()
                color: "#e6ffffff"
                font.family: root.fontFamily
                font.pixelSize: 12
            }

            MouseArea {
                id: sessionMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.sessionIndex = (root.sessionIndex + 1) % sessionModel.count
            }
        }

        Text {
            id: clockText
            anchors.verticalCenter: parent.verticalCenter
            color: "#e6ffffff"
            font.family: root.fontFamily
            font.pixelSize: 13
            text: Qt.formatDateTime(new Date(), root.clockFormat)

            Timer {
                interval: 15000
                running: true
                repeat: true
                onTriggered: clockText.text = Qt.formatDateTime(new Date(), root.clockFormat)
            }
        }
    }

    // Centered Mojave login box
    Item {
        id: loginBox
        width: 280
        height: 240
        property real shakeOffset: 0
        x: Math.round((parent.width - width) / 2) + shakeOffset
        y: Math.round(parent.height * (root.isSeaLion ? 0.50 : 0.45) - height / 2)

        SequentialAnimation {
            id: shakeAnim
            running: false
            NumberAnimation { target: loginBox; property: "shakeOffset"; to: -14; duration: 55 }
            NumberAnimation { target: loginBox; property: "shakeOffset"; to: 14; duration: 55 }
            NumberAnimation { target: loginBox; property: "shakeOffset"; to: -10; duration: 55 }
            NumberAnimation { target: loginBox; property: "shakeOffset"; to: 8; duration: 55 }
            NumberAnimation { target: loginBox; property: "shakeOffset"; to: 0; duration: 55 }
        }

        Connections {
            target: root
            function onWrongTriesChanged() {
                shakeAnim.restart()
            }
        }

        // Round avatar (or rounded square in Sea Lion)
        Item {
            id: avatarFrame
            width: root.isSeaLion ? 88 : 96
            height: root.isSeaLion ? 88 : 96
            anchors.horizontalCenter: parent.horizontalCenter
            y: root.isSeaLion ? 18 : 12

            Rectangle {
                id: avatarFallback
                anchors.fill: parent
                radius: root.isSeaLion ? 8 : width / 2
                color: "#2effffff"
                border.width: 1
                border.color: "#44ffffff"
                visible: avatarImage.status !== Image.Ready

                Text {
                    anchors.centerIn: parent
                    text: root.currentUserRealName().slice(0, 1).toUpperCase()
                    color: "#ffffff"
                    font.family: root.fontFamily
                    font.pixelSize: 36
                    font.bold: true
                }
            }

            Image {
                id: avatarImage
                visible: false
                anchors.fill: parent
                sourceSize: Qt.size(96, 96)
                fillMode: Image.PreserveAspectCrop
                source: root.currentUserIcon()
            }

            Rectangle {
                id: avatarMask
                visible: false
                layer.enabled: true
                anchors.fill: parent
                radius: root.isSeaLion ? 8 : width / 2
            }

            MultiEffect {
                anchors.fill: parent
                visible: avatarImage.status === Image.Ready
                source: avatarImage
                maskEnabled: true
                maskSource: avatarMask
                maskThresholdMin: 0.5
                maskSpreadAtMin: 1.0
            }
        }

        // User name + shadow
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            y: userNameText.y + 1
            text: userNameText.text
            color: "#80000000"
            font: userNameText.font
        }
        Text {
            id: userNameText
            anchors.horizontalCenter: parent.horizontalCenter
            y: 124
            text: root.currentUserRealName()
            color: "#ffffff"
            font.family: root.fontFamily
            font.pixelSize: 20
            font.bold: false
        }

        // Switch user button when multiple users exist
        Text {
            visible: userModel.count > 1
            anchors.horizontalCenter: parent.horizontalCenter
            y: 152
            text: "Switch User"
            color: "#b3ffffff"
            font.family: root.fontFamily
            font.pixelSize: 11
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    root.userIndex = (root.userIndex + 1) % userModel.count
                    passwordInput.text = ""
                    passwordInput.forceActiveFocus()
                }
            }
        }

        // Password field (Mojave translucent pill vs Sea Lion white input)
        Rectangle {
            id: passwordField
            anchors.horizontalCenter: parent.horizontalCenter
            y: userModel.count > 1 ? (root.isSeaLion ? 162 : 174) : (root.isSeaLion ? 156 : 166)
            width: root.isSeaLion ? 180 : 196
            height: root.isSeaLion ? 24 : 26
            radius: root.isSeaLion ? 3 : 5
            color: root.isSeaLion ? "#ffffff" : "#38ffffff"
            border.width: 1
            border.color: root.isSeaLion ? "#8e8e8e" : "#4dffffff"

            Text {
                visible: passwordInput.text === ""
                x: root.isSeaLion ? 7 : 10
                anchors.verticalCenter: parent.verticalCenter
                text: root.errorText !== "" ? root.errorText : (root.isSeaLion ? "Password" : "Enter Password")
                color: root.errorText !== "" ? (root.isSeaLion ? "#c0392b" : "#ffd2cc") : (root.isSeaLion ? "#888888" : "#a6ffffff")
                font.family: root.fontFamily
                font.pixelSize: 13
            }

            TextInput {
                id: passwordInput
                x: root.isSeaLion ? 7 : 10
                width: parent.width - (root.isSeaLion ? 14 : 20) - (arrowButton.visible ? arrowButton.width + 4 : 0)
                anchors.verticalCenter: parent.verticalCenter
                clip: true
                focus: true
                echoMode: TextInput.Password
                passwordMaskDelay: 0
                color: root.isSeaLion ? "#202020" : "#ffffff"
                font.family: root.fontFamily
                font.pixelSize: 13
                onAccepted: root.attemptLogin()
            }

            Rectangle {
                id: arrowButton
                visible: passwordInput.text !== ""
                anchors.right: parent.right
                anchors.rightMargin: 4
                anchors.verticalCenter: parent.verticalCenter
                width: 18
                height: 18
                radius: 9
                color: root.isSeaLion ? "#dcdcdc" : "#44ffffff"

                Text {
                    anchors.centerIn: parent
                    text: "→"
                    color: root.isSeaLion ? "#303030" : "#ffffff"
                    font.pixelSize: 12
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.attemptLogin()
                }
            }
        }
    }

    // Bottom power controls (Sleep / Restart / Shut Down)
    Row {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 44
        spacing: 60

        Repeater {
            model: [
                { label: "Sleep", glyph: "☾", icon: "login-sleep.png", enabled: sddm.canSuspend, action: () => sddm.suspend() },
                { label: "Restart", glyph: "↻", icon: "login-restart.png", enabled: sddm.canReboot, action: () => sddm.reboot() },
                { label: "Shut Down", glyph: "⏻", icon: "login-shutdown.png", enabled: sddm.canPowerOff, action: () => sddm.powerOff() }
            ]
            delegate: Column {
                required property var modelData
                spacing: 8
                opacity: modelData.enabled ? 1.0 : 0.85

                Rectangle {
                    width: 54
                    height: 54
                    radius: 27
                    anchors.horizontalCenter: parent.horizontalCenter
                    color: powerMouse.containsMouse && modelData.enabled ? "#40ffffff" : "#22ffffff"
                    border.width: 0

                    Image {
                        id: powerImg
                        anchors.fill: parent
                        fillMode: Image.PreserveAspectFit
                        source: modelData.icon
                        visible: status === Image.Ready
                    }

                    Text {
                        anchors.centerIn: parent
                        visible: powerImg.status !== Image.Ready
                        text: modelData.glyph
                        color: "#e6ffffff"
                        font.pixelSize: 42
                    }

                    MouseArea {
                        id: powerMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: modelData.enabled
                        cursorShape: modelData.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                        onClicked: modelData.action()
                    }
                }

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: modelData.label
                    color: "#e6ffffff"
                    font.family: root.fontFamily
                    font.pixelSize: 13
                }
            }
        }
    }

    Component.onCompleted: passwordInput.forceActiveFocus()
}
