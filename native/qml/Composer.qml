import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import QtQuick.Dialogs

// Message input: Enter sends, Shift+Enter adds a new line. Files dropped, picked or pasted
// wait above the field as attachments, and go with Enter (or are removed).
ColumnLayout {
    id: composer
    property alias placeholderText: input.placeholderText
    // In a channel thread: pictures go into the thread as replies.
    property bool inThread: false
    signal send(string text)

    // @mentions: people picked from the chat members, sent with their MRI.
    property var mentions: []

    function focusInput() { input.forceActiveFocus() }

    function submit() {
        const text = input.text
        const hasText = text.trim().length > 0
        if (!hasText && attachments.length === 0) return
        // The text goes first, then the attachments: one message each, as before.
        if (hasText) {
            if (mentions.length > 0) backend.sendMessageWithMentions(text, mentions, inThread)
            else composer.send(text)
        }
        if (attachments.length > 0) {
            backend.sendAttachments(attachments.map(a => a.url), inThread)
            attachments = []
        }
        mentions = []
        input.clear()
    }

    // "@" plus what follows it up to the cursor, or null when not writing a mention.
    function mentionQuery() {
        const upToCursor = input.text.substring(0, input.cursorPosition)
        const at = upToCursor.lastIndexOf("@")
        if (at < 0 || (at > 0 && !/\s/.test(upToCursor[at - 1]))) return null
        const q = upToCursor.substring(at + 1)
        if (/[\n]/.test(q) || q.length > 30) return null
        return { at: at, query: q.toLowerCase() }
    }

    function insertMention(member) {
        const m = mentionQuery()
        if (!m) return
        const before = input.text.substring(0, m.at)
        const after = input.text.substring(input.cursorPosition)
        input.text = before + "@" + member.name + " " + after
        input.cursorPosition = before.length + member.name.length + 2
        mentions = mentions.concat([member])
        mentionPopup.close()
    }

    spacing: theme.smallSpacing

    // Where the attachments would go: another chat or thread drops them, so a file staged
    // for one conversation is never sent to another.
    property string target: ""
    onTargetChanged: attachments = []

    // Attachments waiting for Enter: [{url, name, image}].
    property var attachments: []

    function addFiles(urls) {
        const added = []
        for (const u of urls) {
            const url = u.toString()
            if (url === "" || attachments.some(a => a.url === url) || added.some(a => a.url === url)) continue
            added.push({ url: url, name: decodeURIComponent(url.split("/").pop()), image: /\.(png|jpe?g|gif|webp|bmp)$/i.test(url) })
        }
        if (added.length === 0) return
        attachments = attachments.concat(added)
        input.forceActiveFocus()
    }

    function removeAttachment(index) {
        const rest = attachments.slice()
        rest.splice(index, 1)
        attachments = rest
    }

    Flow {
        Layout.fillWidth: true
        visible: composer.attachments.length > 0
        spacing: theme.smallSpacing
        Repeater {
            model: composer.attachments
            delegate: Rectangle {
                id: chip
                required property int index
                required property var modelData
                width: chipRow.implicitWidth + theme.spacing * 2
                height: theme.controlHeight + (modelData.image ? theme.spacing : 0)
                radius: theme.radius
                color: theme.panel
                border.color: theme.line
                RowLayout {
                    id: chipRow
                    anchors.centerIn: parent
                    spacing: theme.spacing
                    Image {
                        visible: chip.modelData.image
                        Layout.preferredWidth: theme.controlHeight
                        Layout.preferredHeight: theme.controlHeight
                        source: chip.modelData.image ? chip.modelData.url : ""
                        sourceSize.width: theme.controlHeight * 2
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                    }
                    Glyph { visible: !chip.modelData.image; name: "attach"; size: theme.textSize; color: theme.dim }
                    QQC2.Label {
                        text: chip.modelData.name.length > 40 ? chip.modelData.name.substring(0, 37) + "…" : chip.modelData.name
                    }
                    IconButton {
                        implicitWidth: theme.controlHeight * 0.8
                        implicitHeight: implicitWidth
                        glyph: "close"
                        glyphSize: theme.smallTextSize
                        tint: theme.dim
                        tip: qsTr("Remove")
                        onClicked: composer.removeAttachment(chip.index)
                    }
                }
            }
        }
    }

    FileDialog {
        id: imagePicker
        title: qsTr("Choose a picture")
        fileMode: FileDialog.OpenFiles
        nameFilters: [qsTr("Images (*.png *.jpg *.jpeg *.gif *.webp *.bmp)")]
        onAccepted: composer.addFiles(selectedFiles)
    }

    FileDialog {
        id: filePicker
        title: qsTr("Choose a file to share")
        fileMode: FileDialog.OpenFiles
        onAccepted: composer.addFiles(selectedFiles)
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: theme.smallSpacing

        // Emoji picker: common emoji, inserted at the cursor.
        IconButton {
            Layout.alignment: Qt.AlignBottom
            glyph: "emoji"
            tip: qsTr("Emoji")
            tint: theme.dim
            enabled: composer.enabled
            onClicked: emojiPopup.open()
            QQC2.Popup {
                id: emojiPopup
                y: -height - theme.smallSpacing
                padding: theme.smallSpacing
                background: Rectangle { color: theme.panel; border.color: theme.line; radius: theme.radius }
                contentItem: Grid {
                    columns: 8
                    spacing: 2
                    Repeater {
                        model: ["😀","😂","😊","😉","😍","🤔","😎","😅","👍","👎","👏","🙏","💪","🙌","👋","🤝",
                                "❤️","🔥","✅","❌","⚠️","⭐","🎉","☕","😢","😡","😮","🤷","👀","💡","📌","📎"]
                        delegate: QQC2.AbstractButton {
                            id: emoji
                            required property string modelData
                            implicitWidth: theme.controlHeight
                            implicitHeight: theme.controlHeight
                            hoverEnabled: true
                            onClicked: {
                                input.insert(input.cursorPosition, modelData)
                                emojiPopup.close()
                                input.forceActiveFocus()
                            }
                            contentItem: QQC2.Label {
                                text: emoji.modelData
                                font.pixelSize: theme.largeTextSize
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle { radius: theme.radius; color: emoji.hovered ? theme.hover : "transparent" }
                        }
                    }
                }
            }
        }
        IconButton {
            Layout.alignment: Qt.AlignBottom
            glyph: "attach"
            tip: qsTr("Attach (pictures can also be pasted with Ctrl+V)")
            tint: theme.dim
            enabled: composer.enabled && !backend.uploading
            onClicked: attachMenu.popup()
            PopupMenu {
                id: attachMenu
                MenuEntry { glyph: "image"; text: qsTr("Picture…"); onTriggered: imagePicker.open() }
                MenuEntry { glyph: "file"; text: qsTr("File (OneDrive/SharePoint)…"); onTriggered: filePicker.open() }
            }
        }
        Spinner {
            Layout.alignment: Qt.AlignVCenter
            visible: backend.uploading
            running: visible
        }
        QQC2.Label {
            visible: backend.uploadProgress >= 0
            text: Math.round(backend.uploadProgress * 100) + "%"
            font.pixelSize: theme.smallTextSize
            color: theme.dim
        }

        QQC2.Popup {
            id: mentionPopup
            y: -height - theme.smallSpacing
            width: Math.min(composer.width, theme.textSize * 24)
            padding: theme.smallSpacing
            property var candidates: []
            background: Rectangle { color: theme.panel; border.color: theme.line; radius: theme.radius }
            contentItem: ListView {
                id: candidates
                implicitHeight: Math.min(contentHeight, theme.textSize * 16)
                WheelScroll { view: candidates }
                clip: true
                model: mentionPopup.candidates
                delegate: ListRow {
                    id: candidate
                    required property var modelData
                    required property int index
                    highlighted: index === 0
                    text: modelData.name
                    onClicked: composer.insertMention(modelData)
                    contentItem: QQC2.Label { text: candidate.modelData.name; elide: Text.ElideRight }
                }
            }
        }

        TextBox {
            id: input
            objectName: "composerInput"
            Layout.fillWidth: true
            Layout.maximumHeight: theme.textSize * 12
            onTextChanged: {
                if (text.length > 0) backend.userTyping()
                const m = composer.mentionQuery()
                if (!m) { mentionPopup.close(); return }
                const list = backend.currentMembers.filter(p => p.name.toLowerCase().indexOf(m.query) >= 0)
                mentionPopup.candidates = list
                if (list.length > 0) { if (!mentionPopup.opened) mentionPopup.open() } else mentionPopup.close()
            }
            Keys.onReturnPressed: event => {
                if (mentionPopup.opened && mentionPopup.candidates.length > 0) { composer.insertMention(mentionPopup.candidates[0]); return }
                if (event.modifiers & Qt.ShiftModifier) event.accepted = false
                else composer.submit()
            }
            Keys.onTabPressed: event => {
                if (mentionPopup.opened && mentionPopup.candidates.length > 0) composer.insertMention(mentionPopup.candidates[0])
                else event.accepted = false
            }
            Keys.onEscapePressed: event => {
                if (mentionPopup.opened) mentionPopup.close()
                else if (composer.attachments.length > 0) composer.attachments = []
                else event.accepted = false
            }
            Keys.onEnterPressed: event => composer.submit()
            // Ctrl+V with a picture in the clipboard attaches the picture.
            Keys.onPressed: event => {
                if (event.matches(StandardKey.Paste) && backend.clipboardHasImage()) {
                    const picture = backend.stageClipboardImage()
                    if (picture.toString() !== "") composer.addFiles([picture])
                    event.accepted = true
                }
            }
        }
        IconButton {
            Layout.alignment: Qt.AlignBottom
            glyph: "send"
            tip: qsTr("Send")
            tint: theme.accent
            enabled: input.text.trim().length > 0 || composer.attachments.length > 0
            onClicked: composer.submit()
        }
    }
}
