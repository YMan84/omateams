import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import OmaTeams
import Omawarp

// Signing in: Teams on the web's sign-in in the helper's own window, or (OMATEAMS_SIGNIN=device)
// Microsoft's device code, typed on the Microsoft page in the user's browser.
Item {
    id: page
    objectName: "login"

    readonly property bool busy: backend.state === Backend.Starting || backend.state === Backend.Connecting
    readonly property bool waitingForCode: backend.state === Backend.WaitingForCode
    // The browser sign-in has no code to show: Microsoft's page is in a window of its own.
    readonly property bool waitingForWindow: waitingForCode && backend.userCode.length === 0

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(parent.width - theme.largeSpacing * 2, theme.textSize * 30)
        spacing: theme.largeSpacing

        QQC2.Label {
            Layout.alignment: Qt.AlignHCenter
            text: "OmaTeams"
            font.pixelSize: theme.largeTextSize * 1.4
            font.bold: true
            color: theme.accent
        }

        Banner {
            Layout.fillWidth: true
            kind: "error"
            text: backend.errorMessage
            visible: text.length > 0 && !page.busy
        }

        // Starting up or connecting with a saved session
        ColumnLayout {
            visible: page.busy
            Layout.alignment: Qt.AlignHCenter
            spacing: theme.spacing
            Spinner { Layout.alignment: Qt.AlignHCenter; running: page.busy }
            QQC2.Label {
                Layout.alignment: Qt.AlignHCenter
                text: backend.statusMessage || qsTr("Starting...")
                color: theme.dim
            }
        }

        // Signed out
        Placeholder {
            visible: !page.busy && !page.waitingForCode
            Layout.fillWidth: true
            glyph: "person"
            text: qsTr("Sign in to Microsoft Teams")
            explanation: qsTr("Use your work account. The sign-in happens on the Microsoft page, in your browser.")
            actionText: qsTr("Sign in")
            actionGlyph: "sign-in"
            onAction: backend.startLogin()
        }

        // Browser sign-in: the window is open, waiting for the user to sign in there
        ColumnLayout {
            visible: page.waitingForWindow
            Layout.fillWidth: true
            spacing: theme.spacing

            QQC2.Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                font.pixelSize: theme.largeTextSize
                text: qsTr("Sign in in the window that opened")
            }
            QQC2.Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                color: theme.dim
                text: qsTr("It closes by itself when you are signed in.")
            }
            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                spacing: theme.spacing
                Spinner { running: page.waitingForWindow }
                QQC2.Label { text: qsTr("Waiting for the sign-in..."); color: theme.dim }
            }
            TextButton {
                Layout.alignment: Qt.AlignHCenter
                glyph: "close"
                text: qsTr("Cancel")
                onClicked: backend.cancelLogin()
            }
        }

        // Device code shown, waiting for the user to sign in
        ColumnLayout {
            visible: page.waitingForCode && !page.waitingForWindow
            Layout.fillWidth: true
            spacing: theme.spacing

            QQC2.Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                font.pixelSize: theme.largeTextSize
                text: qsTr("Enter this code")
            }
            TextEdit {
                Layout.alignment: Qt.AlignHCenter
                readOnly: true
                selectByMouse: true
                text: backend.userCode
                color: theme.text
                selectionColor: theme.selection
                font.family: theme.font
                font.pixelSize: theme.textSize * 2.5
                font.letterSpacing: 4
            }
            QQC2.Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                color: theme.dim
                text: qsTr("on %1 and sign in as usual.").arg(backend.verificationUrl)
            }
            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                spacing: theme.spacing
                TextButton {
                    glyph: "web"
                    text: qsTr("Copy the code and open the page")
                    primary: true
                    onClicked: {
                        backend.copyToClipboard(backend.userCode)
                        Qt.openUrlExternally(backend.verificationUrl)
                    }
                }
                TextButton {
                    glyph: "close"
                    text: qsTr("Cancel")
                    onClicked: backend.cancelLogin()
                }
            }
            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                spacing: theme.spacing
                Spinner { running: page.waitingForCode }
                QQC2.Label { text: qsTr("Waiting for the sign-in..."); color: theme.dim }
            }
        }
    }
}
