import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts

// A dialog over the window: a title, an optional line under it, what it holds, and its buttons
// (none, or Cancel and the accepting one). Enter in a field of it accepts, Esc cancels.
QQC2.Dialog {
    id: dialog
    property string subtitle
    property string acceptText: qsTr("OK")
    property bool showButtons: true
    property bool canAccept: true
    property bool destructive: false
    property real preferredWidth: theme.textSize * 28

    parent: QQC2.Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(parent ? parent.width - theme.largeSpacing * 2 : preferredWidth, preferredWidth)
    modal: true
    focus: true
    padding: theme.largeSpacing
    topPadding: theme.spacing
    closePolicy: QQC2.Popup.CloseOnEscape | QQC2.Popup.CloseOnPressOutside

    background: Rectangle {
        color: theme.background
        border.color: theme.line
        radius: theme.radius
    }
    QQC2.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, theme.light ? 0.3 : 0.5) }

    header: ColumnLayout {
        spacing: theme.smallSpacing
        QQC2.Label {
            Layout.fillWidth: true
            Layout.topMargin: theme.largeSpacing
            Layout.leftMargin: theme.largeSpacing
            Layout.rightMargin: theme.largeSpacing
            text: dialog.title
            font.bold: true
            font.pixelSize: theme.largeTextSize
            elide: Text.ElideRight
        }
        QQC2.Label {
            Layout.fillWidth: true
            Layout.leftMargin: theme.largeSpacing
            Layout.rightMargin: theme.largeSpacing
            visible: dialog.subtitle !== ""
            text: dialog.subtitle
            color: theme.dim
            wrapMode: Text.Wrap
        }
    }

    footer: Item {
        visible: dialog.showButtons
        implicitHeight: dialog.showButtons ? buttons.implicitHeight + theme.largeSpacing * 2 : 0
        RowLayout {
            id: buttons
            anchors.right: parent.right
            anchors.rightMargin: theme.largeSpacing
            anchors.verticalCenter: parent.verticalCenter
            spacing: theme.spacing
            TextButton {
                text: qsTr("Cancel")
                onClicked: dialog.reject()
            }
            TextButton {
                objectName: "dialogAccept"
                text: dialog.acceptText
                primary: !dialog.destructive
                tint: dialog.destructive ? theme.bad : (primary ? theme.accentForeground : theme.text)
                enabled: dialog.canAccept
                onClicked: dialog.accept()
            }
        }
    }
}
