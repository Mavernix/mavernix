// The session's polkit authentication agent: asks for the user's password
// (or waits for a fingerprint touch when `fingerprint_unlock` is enabled and
// pam_fprintd + an enrolled finger are present). The password goes straight
// back to polkit; nothing here keeps it. Wording is the config's [authentication].

import QtQuick
import Quickshell.Io
import Quickshell.Services.Polkit

Item {
    id: authentication

    required property var settings
    property var choices: null
    required property var dialog
    property var fingerprintDialog: null

    readonly property var words: settings.config.authentication ?? ({})
    readonly property bool fpEnabled: choices?.value("authentication", "fingerprint_unlock")
        ?? (words.fingerprint_unlock ?? false)

    PolkitAgent {
        id: agent
    }
    readonly property var flow: agent.isActive ? agent.flow : null
    property bool asking: false
    property bool usingFingerprintDialog: false
    property bool hasEnrolledFinger: false
    property bool pamFprintdEnabled: false
    property bool probeDone: false
    property bool openAfterProbe: false

    readonly property bool fingerprintReady: fpEnabled && hasEnrolledFinger && pamFprintdEnabled

    Process {
        id: probeProcess
        command: [
            "sh", "-c",
            "fp=0; pam=0; "
            + "if command -v fprintd-list >/dev/null 2>&1 && fprintd-list \"${USER:-$(id -un)}\" 2>/dev/null | grep -q '^ - '; then fp=1; fi; "
            + "if grep -qsE '^[[:space:]]*auth[[:space:]]+.*pam_fprintd\\.so' /etc/pam.d/polkit-1 /etc/pam.d/system-auth; then pam=1; fi; "
            + "echo \"$fp:$pam\""
        ]
        stdout: SplitParser {
            onRead: line => {
                const parts = line.trim().split(":")
                if (parts.length === 2) {
                    authentication.hasEnrolledFinger = (parts[0] === "1")
                    authentication.pamFprintdEnabled = (parts[1] === "1")
                }
            }
        }
        onExited: {
            authentication.probeDone = true
            if (authentication.openAfterProbe) {
                authentication.openAfterProbe = false
                if (authentication.flow !== null) {
                    authentication.openActivePrompt()
                }
            }
        }
    }

    onFlowChanged: {
        if (flow === null) {
            openAfterProbe = false
            if (asking) {
                asking = false
                if (usingFingerprintDialog && fingerprintDialog !== null) {
                    fingerprintDialog.dismiss()
                } else {
                    dialog.dismiss()
                }
                usingFingerprintDialog = false
            }
            return
        }
        if (!fpEnabled || fingerprintDialog === null) {
            probeDone = true
            openAfterProbe = false
            return
        }
        probeDone = false
        openAfterProbe = true
        probeProcess.running = false
        probeProcess.running = true
    }

    // After a wrong password polkit asks again.
    readonly property bool wantsAnswer: flow !== null && flow.isResponseRequired
    onWantsAnswerChanged: {
        if (flow === null) {
            return
        }
        if (asking && usingFingerprintDialog && fingerprintDialog !== null) {
            fingerprintDialog.updateRequest({
                waitingForResponse: !flow.isResponseRequired,
                secret: !flow.responseVisible,
                placeholder: words.password_placeholder ?? "Password"
            })
        } else if (wantsAnswer && (!fpEnabled || fingerprintDialog === null || probeDone)) {
            openActivePrompt()
        }
    }

    function openActivePrompt() {
        const request = flow
        if (request === null) {
            return
        }
        if (fingerprintReady && fingerprintDialog !== null) {
            asking = true
            usingFingerprintDialog = true
            fingerprintDialog.open({
                title: request.message,
                text: request.supplementaryMessage,
                badgeIcon: words.icon ?? "dialog-password",
                button: words.button ?? "OK",
                usePasswordButton: words.use_password_button ?? "Use Password…",
                cancel: words.cancel ?? "Cancel",
                placeholder: words.password_placeholder ?? "Password",
                secret: !request.responseVisible,
                isError: false,
                infoText: "",
                fingerprintAvailable: true,
                waitingForResponse: !request.isResponseRequired,
                agreed: typed => {
                    authentication.asking = false
                    authentication.usingFingerprintDialog = false
                    request.submit(typed)
                },
                cancelled: () => {
                    authentication.asking = false
                    authentication.usingFingerprintDialog = false
                    request.cancelAuthenticationRequest()
                }
            })
            return
        }
        asking = true
        usingFingerprintDialog = false
        dialog.ask({
            title: request.message,
            text: request.supplementaryMessage,
            icon: words.icon ?? "dialog-password",
            button: words.button ?? "OK",
            cancel: words.cancel ?? "Cancel",
            field: {
                placeholder: words.password_placeholder ?? "Password",
                secret: !request.responseVisible
            },
            agreed: typed => {
                authentication.asking = false
                request.submit(typed)
            },
            cancelled: () => {
                authentication.asking = false
                request.cancelAuthenticationRequest()
            }
        })
    }
}
