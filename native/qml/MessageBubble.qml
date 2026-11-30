import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import "Icons.js" as Icons

// One message, as a bubble: mine on the right in a tint of the accent, others' on the left with
// their picture. In a channel, posts show a "N replies / Reply" link that opens the thread.
Item {
    id: msg
    required property string id
    required property string from
    required property string content
    required property var timestamp
    required property bool mine
    required property int replyCount
    required property string fromId
    required property string richText
    required property var images   // remote URLs
    required property var files    // [{name, type, url}]
    required property var reactions // [{key, emoji, count, mine, names}]
    required property bool edited
    required property bool deleted
    required property bool mentionsMe
    required property int seenCount   // -1: no "seen" line for this message
    required property int seenTotal
    // Show the thread link (channel posts in the conversation view).
    property bool showThreadLink: false
    signal threadRequested(string postId)

    readonly property var app: QQC2.ApplicationWindow.window
    readonly property real avatarSize: theme.avatarSize
    readonly property real imageMaxWidth: theme.textSize * 22
    readonly property real gutter: theme.largeSpacing

    width: ListView.view ? ListView.view.width : implicitWidth
    height: bubble.height + (seenLine.visible ? seenLine.height + theme.smallSpacing : 0)

    // Read receipt under my newest message, as in Teams.
    QQC2.Label {
        id: seenLine
        visible: msg.mine && msg.seenCount >= 0
        anchors.right: bubble.right
        anchors.top: bubble.bottom
        anchors.topMargin: theme.smallSpacing
        font.pixelSize: theme.smallTextSize
        color: theme.faint
        text: msg.seenTotal <= 1
              ? (msg.seenCount > 0 ? qsTr("👁 Seen") : qsTr("✓ Sent"))
              : (msg.seenCount > 0 ? qsTr("👁 Seen by %1 of %2").arg(msg.seenCount).arg(msg.seenTotal) : qsTr("✓ Sent"))
    }

    HoverHandler { id: hover }

    // React, and the message's menu: beside the bubble while the mouse is over the message.
    Row {
        id: tools
        visible: (hover.hovered || picker.opened || messageMenu.opened) && !msg.deleted
        anchors.verticalCenter: bubble.verticalCenter
        x: msg.mine ? bubble.x - width - theme.smallSpacing : bubble.x + bubble.width + theme.smallSpacing
        layoutDirection: msg.mine ? Qt.RightToLeft : Qt.LeftToRight
        spacing: 0
        IconButton {
            glyph: "emoji"
            tip: qsTr("React")
            tint: theme.dim
            onClicked: picker.open()
            QQC2.Popup {
                id: picker
                y: -height - theme.smallSpacing
                padding: theme.smallSpacing
                background: Rectangle { color: theme.panel; border.color: theme.line; radius: theme.radius }
                contentItem: Row {
                    spacing: theme.smallSpacing
                    Repeater {
                        model: backend.quickReactions()
                        delegate: QQC2.AbstractButton {
                            id: emoji
                            required property var modelData
                            implicitWidth: theme.controlHeight
                            implicitHeight: theme.controlHeight
                            hoverEnabled: true
                            onClicked: {
                                backend.toggleReaction(msg.id, modelData.key)
                                picker.close()
                            }
                            contentItem: QQC2.Label {
                                text: emoji.modelData.emoji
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
        // Reply (quote), copy; own messages also edit and delete.
        IconButton {
            glyph: "menu"
            tip: qsTr("More")
            tint: theme.dim
            onClicked: messageMenu.popup()
            PopupMenu {
                id: messageMenu
                MenuEntry { glyph: "reply"; text: qsTr("Reply"); onTriggered: backend.setQuote(msg.id) }
                MenuEntry { glyph: "copy"; text: qsTr("Copy text"); onTriggered: backend.copyToClipboard(msg.content) }
                MenuLine { visible: msg.mine }
                MenuEntry { visible: msg.mine; glyph: "edit"; text: qsTr("Edit"); onTriggered: msg.app.editMessage(msg.id, msg.content) }
                MenuEntry { visible: msg.mine; glyph: "delete"; text: qsTr("Delete"); onTriggered: msg.app.confirmDelete(msg.id) }
            }
        }
    }

    // Others' messages: their picture (or initials) and availability, as in Teams.
    PresenceAvatar {
        visible: !msg.mine
        x: msg.gutter
        width: msg.avatarSize
        height: msg.avatarSize
        name: msg.from
        mri: msg.mine ? "" : msg.fromId
        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: msg.app.showPerson(msg.fromId) }
    }

    Rectangle {
        id: bubble
        readonly property real maxWidth: msg.width * 0.75
        readonly property real padding: theme.spacing + theme.smallSpacing
        x: msg.mine ? msg.width - width - msg.gutter : msg.gutter + msg.avatarSize + theme.spacing
        width: Math.min(maxWidth, Math.max(header.implicitWidth,
                                           body.visible ? body.implicitWidth : 0,
                                           threadLink.visible ? threadLink.implicitWidth : 0,
                                           msg.images.length > 0 ? msg.imageMaxWidth : 0,
                                           fileList.visible ? fileList.Layout.preferredWidth : 0,
                                           reactionFlow.visible ? reactionFlow.implicitWidth : 0)
                        + padding * 2)
        height: layout.implicitHeight + theme.spacing * 2
        radius: theme.bubbleRadius
        color: msg.deleted ? "transparent" : (msg.mine ? theme.mineBubble : theme.otherBubble)
        // Mentions of me stand out, as in Teams; a deleted message is only an outline.
        border.width: msg.mentionsMe || msg.deleted ? 1 : 0
        border.color: msg.mentionsMe ? theme.bad : theme.line

        ColumnLayout {
            id: layout
            x: bubble.padding
            y: theme.spacing
            width: bubble.width - bubble.padding * 2
            spacing: theme.smallSpacing

            QQC2.Label {
                id: header
                text: (msg.mine ? "" : msg.from + "  ·  ") + Icons.messageTime(msg.timestamp, Qt.locale()) + (msg.edited ? "  ·  " + qsTr("edited") : "")
                font.pixelSize: theme.smallTextSize
                color: { theme.colors; return msg.mine ? theme.dim : theme.person(msg.from) }
                textFormat: Text.PlainText
            }
            TextEdit {
                id: body
                objectName: "messageBody"
                Layout.fillWidth: true
                visible: msg.content.length > 0
                readOnly: true
                selectByMouse: true
                // richText is built by the backend: escaped text, links, bold. The style gives links
                // the theme's color (a TextEdit has no property for it).
                text: "<style>a { color: " + theme.link + "; }</style>" + msg.richText
                textFormat: TextEdit.RichText
                wrapMode: TextEdit.Wrap
                color: msg.deleted ? theme.faint : theme.text
                selectionColor: theme.selection
                selectedTextColor: theme.text
                font.family: theme.font
                font.pixelSize: theme.textSize
                font.italic: msg.deleted
                onLinkActivated: link => Qt.openUrlExternally(link)
                HoverHandler { cursorShape: body.hoveredLink !== "" ? Qt.PointingHandCursor : Qt.IBeamCursor }
            }

            // Pictures in the message; a click opens the picture in the viewer, a right click saves it.
            Repeater {
                model: msg.images
                delegate: Image {
                    id: picture
                    required property string modelData
                    readonly property string localUrl: { backend.mediaRevision; return backend.mediaUrl(modelData) }
                    Layout.preferredWidth: Math.min(msg.imageMaxWidth, layout.width)
                    Layout.preferredHeight: status === Image.Ready
                        ? Math.min(theme.textSize * 20, Layout.preferredWidth * implicitHeight / Math.max(1, implicitWidth))
                        : theme.textSize * 8
                    source: localUrl
                    fillMode: Image.PreserveAspectFit
                    horizontalAlignment: Image.AlignLeft
                    asynchronous: true
                    // Decode at display size: big screenshots do not cost full-size memory.
                    sourceSize.width: msg.imageMaxWidth * 2
                    Rectangle {
                        anchors.fill: parent
                        visible: picture.status !== Image.Ready
                        radius: theme.radius
                        color: theme.panel
                        Spinner { anchors.centerIn: parent; running: picture.localUrl === "" || picture.status === Image.Loading }
                    }
                    MouseArea {
                        anchors.fill: parent
                        enabled: picture.localUrl !== ""
                        cursorShape: Qt.PointingHandCursor
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        onClicked: mouse => {
                            if (mouse.button === Qt.RightButton) imageMenu.popup()
                            else msg.app.showImage(picture.localUrl, picture.modelData)
                        }
                    }
                    PopupMenu {
                        id: imageMenu
                        MenuEntry { glyph: "save"; text: qsTr("Save image"); onTriggered: backend.saveImage(picture.modelData) }
                        MenuEntry { glyph: "open"; text: qsTr("Open"); onTriggered: Qt.openUrlExternally(picture.localUrl) }
                    }
                }
            }

            // Shared files: download, or open in SharePoint / OneDrive in the browser.
            ColumnLayout {
                id: fileList
                visible: msg.files.length > 0
                // A fixed width: deriving it from the bubble (whose width comes from this list)
                // collapsed file-only messages to a tiny square.
                Layout.preferredWidth: Math.min(theme.textSize * 22, bubble.maxWidth - bubble.padding * 2)
                spacing: theme.smallSpacing
                Repeater {
                    model: msg.files
                    delegate: QQC2.AbstractButton {
                        id: file
                        required property var modelData
                        readonly property bool canDownload: !backend.downloading && (modelData.shareUrl || "") !== ""
                        Layout.fillWidth: true
                        implicitHeight: theme.controlHeight + theme.smallSpacing * 2
                        enabled: modelData.url !== ""
                        hoverEnabled: true
                        // A click asks what to do, as Teams does: download or open in the browser.
                        onClicked: fileMenu.popup()
                        PopupMenu {
                            id: fileMenu
                            MenuEntry { glyph: "download"; text: qsTr("Download"); enabled: file.canDownload; onTriggered: backend.downloadFile(file.modelData) }
                            MenuEntry { glyph: "web"; text: qsTr("Open in browser"); onTriggered: Qt.openUrlExternally(file.modelData.url) }
                        }
                        background: Rectangle {
                            radius: theme.radius
                            color: file.hovered ? theme.hover : theme.panel
                            border.color: theme.line
                            border.width: 1
                        }
                        contentItem: RowLayout {
                            spacing: theme.spacing
                            Glyph {
                                Layout.leftMargin: theme.spacing
                                name: Icons.fileIcon(file.modelData.type)
                                color: theme.accent
                            }
                            QQC2.Label {
                                Layout.fillWidth: true
                                text: file.modelData.name
                                elide: Text.ElideMiddle
                            }
                            IconButton {
                                glyph: "download"
                                tip: qsTr("Download to Downloads")
                                enabled: file.canDownload
                                onClicked: backend.downloadFile(file.modelData)
                            }
                        }
                    }
                }
            }

            // Reactions: mine in the accent; a click adds or removes mine.
            Flow {
                id: reactionFlow
                Layout.fillWidth: true
                visible: msg.reactions.length > 0
                spacing: theme.smallSpacing
                Repeater {
                    model: msg.reactions
                    delegate: QQC2.AbstractButton {
                        id: chip
                        required property var modelData
                        topPadding: 1
                        bottomPadding: 1
                        leftPadding: theme.spacing
                        rightPadding: theme.spacing
                        hoverEnabled: true
                        onClicked: backend.toggleReaction(msg.id, modelData.key)
                        background: Rectangle {
                            radius: height / 2
                            color: chip.modelData.mine ? theme.accentSoft : theme.background
                            border.width: 1
                            border.color: chip.modelData.mine ? theme.accent : (chip.hovered ? theme.dim : theme.line)
                        }
                        contentItem: QQC2.Label {
                            text: chip.modelData.emoji + " " + chip.modelData.count
                            font.pixelSize: theme.smallTextSize
                        }
                        QQC2.ToolTip.text: chip.modelData.names
                        QQC2.ToolTip.visible: hovered
                        QQC2.ToolTip.delay: 400
                    }
                }
            }

            QQC2.Label {
                id: threadLink
                visible: msg.showThreadLink
                text: msg.replyCount > 0 ? (msg.replyCount === 1 ? qsTr("1 reply") : qsTr("%1 replies").arg(msg.replyCount)) : qsTr("Reply")
                font.pixelSize: theme.smallTextSize
                font.underline: linkArea.containsMouse
                color: theme.link
                MouseArea {
                    id: linkArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: msg.threadRequested(msg.id)
                }
            }
        }
    }
}
