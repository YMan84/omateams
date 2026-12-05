import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import Omawarp

// Who a person is: picture, role, department, email, with chat and email shortcuts.
ModalDialog {
    id: card
    property string mri
    property var info: ({})
    title: info.name || qsTr("Person")
    preferredWidth: theme.textSize * 30
    showButtons: false

    function show(personMri) {
        mri = personMri
        info = backend.personInfo(personMri)
        open()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: theme.largeSpacing
        RowLayout {
            spacing: theme.largeSpacing
            PresenceAvatar {
                Layout.preferredWidth: theme.avatarSize * 2
                Layout.preferredHeight: theme.avatarSize * 2
                name: card.info.name || ""
                mri: card.mri
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                QQC2.Label { text: card.info.jobTitle || ""; visible: text.length > 0; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                QQC2.Label { text: card.info.department || ""; visible: text.length > 0; color: theme.dim; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                TextEdit {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    readOnly: true
                    selectByMouse: true
                    text: card.info.email || ""
                    color: theme.link
                    selectionColor: theme.selection
                    font.family: theme.font
                    font.pixelSize: theme.textSize
                    wrapMode: TextEdit.WrapAnywhere
                }
            }
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            spacing: theme.spacing
            TextButton {
                glyph: "chat"
                text: qsTr("Chat")
                primary: true
                enabled: card.mri !== "" && card.mri !== backend.selfMriValue
                onClicked: { backend.openChatWith(card.mri); card.close() }
            }
            TextButton {
                glyph: "email"
                text: qsTr("Email")
                visible: (card.info.email || "") !== ""
                onClicked: Qt.openUrlExternally("mailto:" + card.info.email)
            }
            TextButton { text: qsTr("Close"); onClicked: card.close() }
        }
    }
}
