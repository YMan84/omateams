import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import QtQuick.Dialogs
import OmaTeams
import Omawarp

// Message input, a card floating over the bottom of the chat as in Teams: the text, then the
// emoji, attach and code-block buttons and Send. Enter sends, Shift+Enter adds a new line (inside a
// code block Enter adds a line too; Ctrl+Enter always sends). Ctrl+Shift+C (or the code button)
// puts the selected lines in a code block, or starts an empty one. The text is plain with
// Markdown (content.h textToHtml): code blocks, `code` and web addresses are colored as they will
// be sent (MarkdownHighlighter). Files dropped, picked or pasted wait above the field as
// attachments, and go with Enter (or are removed). Pictures go in the same message as the text,
// after it; while they upload the box keeps everything, and keeps it when an upload fails.
ColumnLayout {
    id: composer
    property alias placeholderText: input.placeholderText
    // In a channel thread: pictures go into the thread as replies.
    property bool inThread: false
    signal send(string text)

    // @mentions: people picked from the chat members, sent with their MRI.
    property var mentions: []

    function focusInput() { input.forceActiveFocus() }

    // Is the cursor inside a code block (after an odd number of ``` lines)?
    function inCodeBlock() {
        const before = input.text.substring(0, input.cursorPosition).split("\n")
        before.pop() // the cursor's own line
        return before.filter(l => l.trim().startsWith("```")).length % 2 === 1
    }
    // The selected lines (whole lines) in a code block, or an empty block at the cursor with the
    // cursor in it. The fences are lines of their own.
    function insertCodeBlock() {
        const text = input.text
        const start = input.selectionStart, end = input.selectionEnd
        if (start !== end) {
            const from = text.lastIndexOf("\n", start - 1) + 1
            let to = text.indexOf("\n", end > start && text[end - 1] === "\n" ? end - 1 : end)
            if (to < 0) to = text.length
            const block = "```\n" + text.substring(from, to) + "\n```"
            input.text = text.substring(0, from) + block + text.substring(to)
            input.cursorPosition = from + block.length
        } else {
            const before = start > 0 && text[start - 1] !== "\n" ? "\n" : ""
            const after = start < text.length && text[start] !== "\n" ? "\n" : ""
            input.insert(start, before + "```\n\n```" + after)
            input.cursorPosition = start + before.length + 4
        }
        input.forceActiveFocus()
    }

    // The number of the text-and-pictures message on its way (backend.sendWithPictures), 0 when none.
    property int pendingSend: 0
    readonly property bool sending: pendingSend > 0

    function submit() {
        if (sending) return
        const text = input.text
        const hasText = text.trim().length > 0
        if (!hasText && attachments.length === 0) return
        const pictures = attachments.filter(a => a.image)
        if (pictures.length > 0) {
            // The text and the pictures as one message, as Teams sends a pasted picture; the box
            // is cleared when it is on its way (finishSend), and kept when it cannot be sent.
            pendingSend = backend.sendWithPictures(hasText ? text : "", hasText ? mentions : [], pictures.map(a => a.url), inThread)
            return
        }
        if (hasText) {
            if (mentions.length > 0) backend.sendMessageWithMentions(text, mentions, inThread)
            else composer.send(text)
        }
        finishSend()
    }

    // The message went: the other files follow it (one message each), and the box is emptied.
    function finishSend() {
        const files = attachments.filter(a => !a.image)
        if (files.length > 0) backend.sendAttachments(files.map(a => a.url), inThread)
        attachments = []
        mentions = []
        input.clear()
    }

    Connections {
        target: backend
        function onPicturesMessageDone(id, sent) {
            if (id !== composer.pendingSend) return
            composer.pendingSend = 0
            if (sent) composer.finishSend()
        }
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

    // The members whose names contain what follows the "@", in the popup; closed when there are none.
    function refreshMentions() {
        const m = mentionQuery()
        if (!m) { mentionPopup.close(); return }
        const list = backend.currentMembers.filter(p => p.name.toLowerCase().indexOf(m.query) >= 0)
        mentionPopup.candidates = list
        if (list.length > 0) { if (!mentionPopup.opened) mentionPopup.open() } else mentionPopup.close()
    }
    // A channel's roster and new names come in after it opens: an "@" typed before them is answered then.
    Connections {
        target: backend
        function onCurrentMembersChanged() { if (input.activeFocus) composer.refreshMentions() }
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
    onTargetChanged: {
        // A message on its way still goes where it was written; what it carries leaves the box.
        if (sending) {
            pendingSend = 0
            mentions = []
            input.clear()
        }
        attachments = []
    }

    // Attachments waiting for Enter: [{url, name, image}].
    property var attachments: []

    function addFiles(urls) {
        if (sending) return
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
                        enabled: !composer.sending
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

    // The card: the text, then the buttons and Send, all inside one frame.
    Rectangle {
        id: card
        objectName: "composerCard"
        Layout.fillWidth: true
        implicitHeight: row.implicitHeight + theme.smallSpacing * 2
        radius: theme.radius * 1.5
        color: theme.panel
        border.width: 1
        // Focused, three quarters of the way to the accent (as the other fields).
        border.color: input.activeFocus ? theme.mix(theme.line, theme.accent, 0.75) : theme.line

        RowLayout {
            id: row
            anchors.fill: parent
            anchors.margins: theme.smallSpacing
            anchors.leftMargin: theme.smallSpacing / 2
            spacing: theme.smallSpacing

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
                    WheelScroll { view: candidates; lineHeight: theme.textSize * 1.6 }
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
                Layout.alignment: Qt.AlignVCenter
                objectName: "composerInput"
                Layout.fillWidth: true
                Layout.maximumHeight: theme.textSize * 12
                framed: false
                readOnly: composer.sending
                onTextChanged: {
                    if (text.length > 0) backend.userTyping()
                    composer.refreshMentions()
                }
                Keys.onReturnPressed: event => {
                    if (mentionPopup.opened && mentionPopup.candidates.length > 0) { composer.insertMention(mentionPopup.candidates[0]); return }
                    if (event.modifiers & Qt.ControlModifier) composer.submit()
                    else if ((event.modifiers & Qt.ShiftModifier) || composer.inCodeBlock()) event.accepted = false
                    else composer.submit()
                }
                Keys.onTabPressed: event => {
                    if (mentionPopup.opened && mentionPopup.candidates.length > 0) composer.insertMention(mentionPopup.candidates[0])
                    else event.accepted = false
                }
                Keys.onEscapePressed: event => {
                    if (mentionPopup.opened) mentionPopup.close()
                    else if (composer.attachments.length > 0 && !composer.sending) composer.attachments = []
                    else event.accepted = false
                }
                Keys.onEnterPressed: event => composer.submit()
                // Ctrl+V with a picture in the clipboard attaches the picture.
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_C && (event.modifiers & Qt.ControlModifier) && (event.modifiers & Qt.ShiftModifier)) {
                        composer.insertCodeBlock()
                        event.accepted = true
                        return
                    }
                    if (event.matches(StandardKey.Paste) && backend.clipboardHasImage()) {
                        const picture = backend.stageClipboardImage()
                        if (picture.toString() !== "") composer.addFiles([picture])
                        event.accepted = true
                    }
                }
            }
            MarkdownHighlighter {
                textDocument: input.textDocument
                codeColor: theme.text
                codeBackground: theme.raised
                fenceColor: theme.dim
                linkColor: theme.link
            }
            // Emoji, from the window's picker (searchable, the most used first), put in at the cursor.
            IconButton {
                id: emojiButton
                objectName: "composerEmojiButton"
                Layout.alignment: Qt.AlignBottom
                glyph: "emoji"
                tip: qsTr("Emoji")
                tint: theme.dim
                enabled: composer.enabled
                onClicked: QQC2.ApplicationWindow.window.pickEmoji(emojiButton, false, (key, emoji) => {
                    input.insert(input.cursorPosition, emoji)
                    input.forceActiveFocus()
                })
            }
            IconButton {
                Layout.alignment: Qt.AlignBottom
                glyph: "attach"
                tip: qsTr("Attach (pictures can also be pasted with Ctrl+V)")
                tint: theme.dim
                enabled: composer.enabled && !backend.uploading && !composer.sending
                onClicked: attachMenu.popup()
                PopupMenu {
                    id: attachMenu
                    MenuEntry { glyph: "image"; text: qsTr("Picture…"); onTriggered: imagePicker.open() }
                    MenuEntry { glyph: "file"; text: qsTr("File (OneDrive/SharePoint)…"); onTriggered: filePicker.open() }
                }
            }
            IconButton {
                objectName: "codeBlockButton"
                Layout.alignment: Qt.AlignBottom
                glyph: "code"
                tip: qsTr("Code block (Ctrl+Shift+C)")
                tint: theme.dim
                enabled: composer.enabled
                onClicked: composer.insertCodeBlock()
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

            Rectangle {
                Layout.alignment: Qt.AlignBottom
                Layout.bottomMargin: theme.controlHeight * 0.2
                implicitWidth: 1
                implicitHeight: theme.controlHeight * 0.6
                color: theme.line
            }
            IconButton {
                objectName: "sendButton"
                Layout.alignment: Qt.AlignBottom
                glyph: "send"
                tip: qsTr("Send")
                tint: theme.accent
                enabled: !composer.sending && (input.text.trim().length > 0 || composer.attachments.length > 0)
                onClicked: composer.submit()
            }
        }
    }
}
