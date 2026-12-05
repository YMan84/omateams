import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import Omawarp

// Search people in the organization and open (or create) a chat with them.
ModalDialog {
    id: dialog
    // Set to a group chat id: the person picked is added to that chat instead.
    property string addToChat: ""
    title: addToChat !== "" ? qsTr("Add people") : qsTr("New chat")
    preferredWidth: theme.textSize * 32
    showButtons: false

    onOpened: { search.text = ""; search.forceActiveFocus() }

    // Wait for a short pause in typing before asking the server.
    Timer {
        id: debounce
        interval: 300
        onTriggered: backend.searchPeople(search.text)
    }

    function pick(person) {
        if (dialog.addToChat !== "") backend.addMembers(dialog.addToChat, [person.mri])
        else backend.startChatWith(person.mri, person.name)
        dialog.close()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: theme.spacing

        InputField {
            id: search
            Layout.fillWidth: true
            glyph: "search"
            placeholderText: qsTr("Search people by name or email")
            onTextChanged: debounce.restart()
            // Enter takes the first person found.
            onAccepted: if (results.count > 0) dialog.pick(backend.peopleResults[0])
        }

        ThemedList {
            id: results
            Layout.fillWidth: true
            Layout.preferredHeight: theme.textSize * 24
            model: backend.peopleResults
            emptyText: search.text.length < 1 ? qsTr("Type a name") : qsTr("Nobody found")
            delegate: ListRow {
                id: person
                required property var modelData
                onClicked: dialog.pick(modelData)
                contentItem: RowLayout {
                    spacing: theme.spacing
                    PresenceAvatar {
                        Layout.preferredWidth: theme.avatarSize
                        Layout.preferredHeight: theme.avatarSize
                        name: person.modelData.name
                        mri: person.modelData.mri
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        QQC2.Label { Layout.fillWidth: true; text: person.modelData.name; elide: Text.ElideRight }
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: person.modelData.email
                            visible: text.length > 0
                            font.pixelSize: theme.smallTextSize
                            color: theme.dim
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }
    }
}
