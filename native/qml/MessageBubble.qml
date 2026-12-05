import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Effects
import QtQuick.Layouts
import "Icons.js" as Icons
import Omawarp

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
    required property string rootId // channels: the post a reply belongs to (a search hit can be a reply)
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
    // A reply's quoted message: who wrote it, its text, its time ("" and 0 when it is no reply).
    required property string quoteFrom
    required property string quoteText
    required property var quoteTime
    // Show the thread link (channel posts in the conversation view).
    property bool showThreadLink: false
    readonly property bool inThread: msg.rootId !== "" && msg.rootId !== msg.id
    signal threadRequested(string postId)
    // A Ctrl+F hit: its chip shows it in the chat (jumpRequested) instead of opening a thread.
    property bool searchHit: false
    signal jumpRequested(string messageId)
    // Reply (quote it in the next message): the page decides whose quote it is, the chat's or the thread's.
    signal quoteRequested(string messageId)
    // A click on the quote card: go to the message it quotes (its id is its time).
    signal quoteClicked(string messageId)
    // The message jumped to: outlined for a moment.
    property bool highlighted: false

    readonly property var app: QQC2.ApplicationWindow.window
    readonly property bool animate: app ? app.animate === true : false

    function like() {
        if (msg.deleted || msg.reactions.some(r => r.key === "like" && r.mine)) return
        msg.react("like")
    }
    // Adds or takes back a reaction; one added counts toward the quick reactions (emojis.quick).
    function react(key) {
        if (!msg.reactions.some(r => r.key === key && r.mine)) emojis.recordUse(key)
        backend.toggleReaction(msg.id, key)
    }
    // The picker opens beside `button`; its pick reacts (the picker counts it already).
    function pickReaction(button) {
        msg.app.pickEmoji(button, msg.mine, key => backend.toggleReaction(msg.id, key), true)
    }
    readonly property bool picking: msg.app && msg.app.emojiAnchor !== null
                                    && (msg.app.emojiAnchor === reactButton || msg.app.emojiAnchor === addReaction)
    readonly property real avatarSize: theme.avatarSize
    readonly property real imageMaxWidth: theme.textSize * 22
    readonly property real gutter: theme.largeSpacing

    width: ListView.view ? ListView.view.width : implicitWidth
    // The reactions hang half over the bubble's bottom edge, as in Teams.
    // The reply and reaction chips hang half over the bubble's bottom edge, as in Teams.
    readonly property bool hasChips: reactions.visible || replyChip.visible
    height: bubble.height + (hasChips ? theme.controlHeight / 2 + theme.smallSpacing : 0)

    HoverHandler { id: hover }

    // React, and the message's menu: beside the bubble while the mouse is over the message.
    Row {
        id: tools
        visible: (hover.hovered || msg.picking || messageMenu.opened) && !msg.deleted
        anchors.verticalCenter: bubble.verticalCenter
        x: msg.mine ? bubble.x - width - theme.smallSpacing : bubble.x + bubble.width + theme.smallSpacing
        layoutDirection: msg.mine ? Qt.RightToLeft : Qt.LeftToRight
        spacing: 0
        IconButton {
            id: reactButton
            objectName: "reactButton"
            glyph: "emoji"
            tip: qsTr("React")
            tint: theme.dim
            onClicked: msg.pickReaction(reactButton)
        }
        // Reply (quote), copy the text or the message's id (to name it, testing: omateams-read and the
        // database know messages by it); own messages also edit and delete.
        IconButton {
            glyph: "menu"
            tip: qsTr("More")
            tint: theme.dim
            onClicked: messageMenu.popup()
            PopupMenu {
                id: messageMenu
                MenuEntry { objectName: "replyEntry"; glyph: "reply"; text: qsTr("Reply"); onTriggered: msg.quoteRequested(msg.id) }
                MenuEntry { glyph: "copy"; text: qsTr("Copy text"); onTriggered: backend.copyToClipboard(msg.content) }
                MenuEntry { objectName: "copyIdEntry"; glyph: "copy"; text: qsTr("Copy message ID"); onTriggered: backend.copyToClipboard(msg.id) }
                MenuLine { visible: msg.mine }
                MenuEntry { visible: msg.mine; glyph: "edit"; text: qsTr("Edit"); onTriggered: msg.app.editMessage(msg.id, msg.content) }
                MenuEntry { visible: msg.mine; glyph: "delete"; text: qsTr("Delete"); onTriggered: msg.app.confirmDelete(msg.id) }
            }
        }
    }

    // The writer's picture (or initials), their availability around it as in the left column:
    // others' at the left of their messages, mine at the right of mine, so both sides look alike.
    // Mine can be turned off in Settings (preferences.showOwnAvatar); my bubbles then take its place.
    readonly property bool avatarShown: !msg.mine || preferences.showOwnAvatar
    PresenceAvatar {
        objectName: "messageAvatar"
        visible: msg.avatarShown
        x: msg.mine ? msg.width - msg.gutter - msg.avatarSize : msg.gutter
        width: msg.avatarSize
        height: msg.avatarSize
        name: msg.mine ? backend.selfDisplayName : msg.from
        mri: msg.mine ? backend.selfMriValue : msg.fromId
        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: msg.app.showPerson(msg.mine ? backend.selfMriValue : msg.fromId) }
    }

    // The message jumped to glows softly in the accent for a moment: a blurred copy of the bubble's
    // shape behind it. It comes up twice to draw the eye, fading in, dimming and coming back, then
    // fades out (2.5 s, within the 3 s the page marks it for; the mark ending sooner, another jump, fades it
    // at once). Its layer exists only while it shows. A bubble made while already marked (the jump
    // marks the message before scrolling to it) starts the pulse when it is completed.
    onHighlightedChanged: msg.highlighted ? glowIn.restart() : glowOut.restart()
    Component.onCompleted: if (msg.highlighted) glowIn.restart()
    SequentialAnimation {
        id: glowIn
        objectName: "glowPulse"
        ScriptAction { script: glowOut.stop() }
        NumberAnimation { target: glow; property: "opacity"; to: 1; duration: 400; easing.type: Easing.OutCubic }
        NumberAnimation { target: glow; property: "opacity"; to: 0.3; duration: 800; easing.type: Easing.InOutSine }
        NumberAnimation { target: glow; property: "opacity"; to: 1; duration: 800; easing.type: Easing.InOutSine }
        NumberAnimation { target: glow; property: "opacity"; to: 0; duration: 500; easing.type: Easing.InOutSine }
    }
    SequentialAnimation {
        id: glowOut
        ScriptAction { script: glowIn.stop() }
        NumberAnimation { target: glow; property: "opacity"; to: 0; duration: 250; easing.type: Easing.OutCubic }
    }
    Item {
        id: glow
        objectName: "jumpGlow"
        x: bubble.x
        y: bubble.y
        width: bubble.width
        height: bubble.height
        opacity: 0
        visible: opacity > 0
        Rectangle {
            id: glowShape
            anchors.fill: parent
            anchors.margins: -4 // a little wider than the bubble, so the glow reaches out from under it
            radius: bubble.radius + 4
            color: theme.accent
            visible: false
            layer.enabled: glow.visible
        }
        MultiEffect {
            anchors.fill: glowShape
            source: glowShape
            autoPaddingEnabled: true
            blurEnabled: true
            blurMax: 24
            blur: 1.0
        }
    }

    Rectangle {
        id: bubble
        objectName: "bubble"
        readonly property real maxWidth: msg.width * 0.75
        readonly property real padding: theme.spacing + theme.smallSpacing
        x: msg.mine ? msg.width - width - msg.gutter - (msg.avatarShown ? msg.avatarSize + theme.spacing : 0)
                    : msg.gutter + msg.avatarSize + theme.spacing
        width: Math.min(maxWidth, Math.max(header.implicitWidth,
                                           quote.visible ? quote.implicitWidth : 0,
                                           body.visible ? body.implicitWidth : 0,
                                           msg.images.length > 0 ? msg.imageMaxWidth : 0,
                                           fileList.visible ? fileList.Layout.preferredWidth : 0,
                                           // the reactions at the left and the reply chip at the right, side by side
                                           (replyChip.visible ? replyChip.implicitWidth + theme.spacing : 0)
                                               + (reactions.visible ? reactions.implicitWidth : 0))
                        + padding * 2)
        // Room at the bottom for the half of the chips that hangs inside.
        height: layout.implicitHeight + theme.spacing * 2 + (msg.hasChips ? Math.round(theme.controlHeight / 2) : 0)

        // A double click likes the message (adds my 👍; one already there stays).
        TapHandler {
            acceptedButtons: Qt.LeftButton
            gesturePolicy: TapHandler.DragThreshold
            onDoubleTapped: msg.like()
        }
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

            // The top line: who wrote it (others) at the left, the time at the right, and after it, on
            // my newest message in a chat, whether it was seen.
            RowLayout {
                id: header
                Layout.fillWidth: true
                spacing: theme.largeSpacing
                QQC2.Label {
                    id: author
                    Layout.fillWidth: true
                    text: msg.mine ? "" : msg.from
                    font.pixelSize: theme.smallTextSize
                    color: { theme.colors; return msg.mine ? theme.faint : theme.person(msg.from) }
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                }
                // The time, and my newest message's mark close beside it.
                RowLayout {
                    spacing: theme.smallSpacing
                    QQC2.Label {
                        id: time
                        text: Icons.messageTime(msg.timestamp, Qt.locale()) + (msg.edited ? "  ·  " + qsTr("edited") : "")
                        font.pixelSize: theme.smallTextSize
                        color: theme.dim
                        textFormat: Text.PlainText
                    }
                    // My newest message's mark, as messaging apps show it: a tick when sent, an eye when seen
                    // (who saw it in the tooltip). One slot of a fixed width, there from the first frame, a
                    // tick until the read positions arrive, so nothing moves when they do.
                    Glyph {
                        objectName: "readMark"
                        visible: msg.mine && msg.seenCount >= 0
                        Layout.preferredWidth: theme.smallTextSize * 1.4
                        name: msg.seenCount > 0 ? "eye" : "check"
                        size: theme.smallTextSize
                        color: msg.seenCount > 0 ? theme.dim : theme.faint
                        readonly property string tip: msg.seenCount <= 0 ? qsTr("Sent")
                            : msg.seenTotal <= 1 ? qsTr("Seen") : qsTr("Seen by %1 of %2").arg(msg.seenCount).arg(msg.seenTotal)
                        Accessible.ignored: false
                        Accessible.name: tip
                        HoverHandler { id: readHover }
                        QQC2.ToolTip.visible: readHover.hovered
                        QQC2.ToolTip.text: tip
                        QQC2.ToolTip.delay: 600
                    }
                }
            }
            // The message this one replies to, as in Teams: a card with a bar at its left, the
            // author and time over the quoted text. A click goes to that message; the card takes the
            // click, so a double click on it does not like the message.
            Rectangle {
                id: quote
                objectName: "replyQuote"
                visible: msg.quoteFrom !== "" || msg.quoteText !== ""
                MouseArea {
                    anchors.fill: parent
                    enabled: msg.quoteTime > 0
                    cursorShape: Qt.PointingHandCursor
                    onClicked: msg.quoteClicked(String(msg.quoteTime))
                }
                Layout.fillWidth: true
                implicitWidth: quoteColumn.implicitWidth + theme.spacing * 3 + 3
                implicitHeight: quoteColumn.implicitHeight + theme.spacing * 2
                radius: theme.radius
                color: theme.background
                border.width: 1
                border.color: theme.line
                Rectangle {
                    x: theme.spacing
                    y: theme.spacing
                    width: 3
                    height: parent.height - theme.spacing * 2
                    radius: 1.5
                    color: theme.faint
                }
                ColumnLayout {
                    id: quoteColumn
                    x: theme.spacing * 2 + 3
                    y: theme.spacing
                    width: parent.width - x - theme.spacing
                    spacing: 2
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: msg.quoteFrom + (msg.quoteTime > 0 ? "  " + Icons.messageTime(msg.quoteTime, Qt.locale()) : "")
                        font.pixelSize: theme.smallTextSize
                        color: theme.dim
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: msg.quoteText
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        maximumLineCount: 3
                        elide: Text.ElideRight
                    }
                }
            }
            TextEdit {
                id: body
                objectName: "messageBody"
                Layout.fillWidth: true
                visible: msg.content.length > 0
                readOnly: true
                selectByMouse: true
                // richText is built by the backend: escaped text, links, bold, code blocks. The style gives links
                // the theme's color (a TextEdit has no property for it). An organization's emoji
                // (its name between markers) becomes its picture, a little taller than the text, as
                // in Teams, once downloaded; its name until then. The picture is the animated one (a
                // GIF with a transparent background, as Teams shows); inside the text it stands
                // still on its first frame, which costs nothing. Reactions animate.
                readonly property int emojiSize: Math.round(theme.textSize * 1.45)
                text: {
                    backend.mediaRevision
                    const withEmoji = msg.richText.replace(/<!--emoji:([^>]*?)-->(.*?)<!--\/emoji-->/g, (all, key, name) => {
                        const picture = backend.reactionPicture(key, true)
                        return picture === "" ? name
                            : "<img src=\"" + picture + "\" width=\"" + emojiSize + "\" height=\"" + emojiSize + "\" style=\"vertical-align: middle\">"
                    })
                    // A quote ("> …", Teams' <blockquote>) as Teams shows one: a framed box, darker
                    // than the bubble, with a bar at its left. Qt's text only indents a blockquote;
                    // a table of two cells (the bar, the text) can have the frame and the colors.
                    const quoteBox = theme.mix(bubble.color, theme.background, 0.55)
                    const withQuotes = withEmoji
                        .replace(/<blockquote\b[^>]*>/gi,
                                 "<table cellspacing=\"0\" cellpadding=\"0\" style=\"background-color: " + quoteBox + "; margin-top: 2px;\"><tr>"
                                 + "<td width=\"3\" style=\"background-color: " + theme.faint + "; padding: 6px 0px;\">&#8203;</td>"
                                 + "<td style=\"padding: 6px 12px 6px 10px;\">")
                        .replace(/<\/blockquote>/gi, "</td></tr></table>")
                    // A code block (<pre>, terminal output) wraps like the rest: Qt never wraps a
                    // plain <pre>, and its long lines ran out of the bubble.
                    return "<style>a { color: " + theme.link + "; } pre { white-space: pre-wrap; }</style>" + withQuotes
                }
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
                // The text takes a double click for selecting a word: the like is asked for here too.
                TapHandler {
                    acceptedButtons: Qt.LeftButton
                    gesturePolicy: TapHandler.DragThreshold
                    onDoubleTapped: msg.like()
                }
            }

            // Pictures in the message; a click opens the picture in the viewer, a right click saves it.
            // A GIF plays while the window is in front (msg.animate), as Teams plays them; other
            // pictures are a plain Image, decoded off the interface thread.
            Repeater {
                model: msg.images
                delegate: Item {
                    id: picture
                    objectName: "messagePicture"
                    required property string modelData
                    readonly property string localUrl: { backend.mediaRevision; return backend.mediaUrl(modelData) }
                    readonly property bool animated: { backend.mediaRevision; return localUrl !== "" && backend.mediaAnimated(modelData) }
                    readonly property Image shown: animated && movie.item ? movie.item : still
                    readonly property int status: shown.status
                    // The picture's shape (height over width): from the downloaded file's header before
                    // it is decoded (backend.mediaSize), so the bubble has its final height at once and
                    // nothing around it moves when the picture appears; 0 while not downloaded. (localUrl
                    // first: asking for it is what makes the cache look for the file.)
                    readonly property size fileSize: { backend.mediaRevision; localUrl; return backend.mediaSize(modelData) }
                    readonly property real shape: status === Image.Ready ? shown.implicitHeight / Math.max(1, shown.implicitWidth)
                                                : fileSize.width > 0 ? fileSize.height / fileSize.width : 0
                    Layout.preferredWidth: Math.min(msg.imageMaxWidth, layout.width)
                    Layout.preferredHeight: shape > 0 ? Math.min(theme.textSize * 20, Layout.preferredWidth * shape) : theme.textSize * 8
                    Image {
                        id: still
                        anchors.fill: parent
                        source: picture.animated ? "" : picture.localUrl
                        fillMode: Image.PreserveAspectFit
                        horizontalAlignment: Image.AlignLeft
                        asynchronous: true
                        // Decode at display size: big screenshots do not cost full-size memory.
                        sourceSize.width: msg.imageMaxWidth * 2
                    }
                    // Made only for a GIF: a still picture carries no animated one.
                    Loader {
                        id: movie
                        anchors.fill: parent
                        active: picture.animated
                        sourceComponent: AnimatedImage {
                            objectName: "messageGif"
                            source: picture.localUrl
                            fillMode: Image.PreserveAspectFit
                            horizontalAlignment: Image.AlignLeft
                            playing: msg.animate
                        }
                    }
                    Rectangle {
                        anchors.fill: parent
                        visible: picture.status !== Image.Ready
                        radius: theme.radius
                        color: theme.panel
                        // Still, not a spinner: a picture that never downloads would keep the window
                        // drawing for good (tst_window: an idle window draws nothing).
                        Glyph { anchors.centerIn: parent; name: "image"; size: theme.iconSize * 1.6; color: theme.faint }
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

        }
    }

    // Reactions: chips over the bubble's bottom edge at its left, a big emoji and its
    // count, mine framed in the accent; a click adds or removes mine, the last chip adds another.
    Row {
        id: reactions
        objectName: "reactions"
        visible: msg.reactions.length > 0 && !msg.deleted
        z: 1
        x: bubble.x + bubble.padding
        y: bubble.y + bubble.height - Math.round(height / 2)
        spacing: theme.smallSpacing
        Repeater {
            model: msg.reactions
            delegate: QQC2.AbstractButton {
                id: chip
                required property var modelData
                // An organization's own emoji (":name:") is a picture, once downloaded.
                readonly property string picture: { backend.mediaRevision; return modelData.emoji.startsWith(":") ? backend.reactionPicture(modelData.key, true) : "" }
                implicitHeight: theme.controlHeight
                leftPadding: theme.spacing + 2
                rightPadding: theme.spacing + 2
                hoverEnabled: true
                onClicked: msg.react(modelData.key)
                background: Rectangle {
                    radius: height / 2
                    color: chip.modelData.mine ? theme.accentSoft : (chip.hovered ? theme.raised : theme.panel)
                    border.width: 1
                    border.color: chip.modelData.mine ? theme.accent : theme.line
                }
                contentItem: Row {
                    spacing: theme.smallSpacing + 1
                    // Its animated picture (a GIF with a transparent background, as Teams shows),
                    // playing while the window is in front.
                    AnimatedImage {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: chip.picture !== "" && status === AnimatedImage.Ready
                        source: chip.picture
                        width: Math.round(theme.textSize * 1.35)
                        height: width
                        playing: msg.animate
                        fillMode: Image.PreserveAspectFit
                    }
                    QQC2.Label {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: chip.picture === ""
                        text: chip.modelData.emoji
                        // An emoji grows; an organization's own (":name:") stays text-sized.
                        font.pixelSize: text.startsWith(":") ? theme.smallTextSize : Math.round(theme.textSize * 1.35)
                        color: theme.dim
                    }
                    QQC2.Label {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: chip.modelData.count > 1
                        text: chip.modelData.count
                        font.pixelSize: theme.smallTextSize
                        color: chip.modelData.mine ? theme.accent : theme.dim
                    }
                }
                QQC2.ToolTip.text: chip.modelData.names
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.delay: 400
            }
        }
        QQC2.AbstractButton {
            id: addReaction
            implicitHeight: theme.controlHeight
            implicitWidth: implicitHeight + theme.spacing
            hoverEnabled: true
            onClicked: msg.pickReaction(addReaction)
            background: Rectangle {
                radius: height / 2
                color: parent.hovered ? theme.raised : theme.panel
                border.width: 1
                border.color: theme.line
            }
            contentItem: Glyph { name: "emoji"; size: theme.textSize; color: theme.dim }
            QQC2.ToolTip.text: qsTr("React")
            QQC2.ToolTip.visible: hovered
            QQC2.ToolTip.delay: 600
        }
    }

    // A channel post's replies: a chip over the bubble's bottom edge at its right, "N
    // replies" (or "Reply" when there is none yet), opening the thread.
    QQC2.AbstractButton {
        id: replyChip
        objectName: "replyChip"
        visible: (msg.showThreadLink || msg.searchHit) && !msg.deleted
        z: 1
        x: bubble.x + bubble.width - width - bubble.padding
        y: bubble.y + bubble.height - Math.round(height / 2)
        implicitHeight: theme.controlHeight
        leftPadding: theme.spacing + 2
        rightPadding: theme.spacing + 4
        hoverEnabled: true
        onClicked: msg.searchHit ? msg.jumpRequested(msg.id) : msg.threadRequested(msg.inThread ? msg.rootId : msg.id)
        background: Rectangle {
            radius: height / 2
            color: replyChip.hovered ? theme.raised : theme.panel
            border.width: 1
            border.color: theme.line
        }
        contentItem: Row {
            spacing: theme.smallSpacing + 1
            Glyph { anchors.verticalCenter: parent.verticalCenter; name: msg.searchHit ? "open" : "reply"; size: theme.smallTextSize; color: theme.link }
            QQC2.Label {
                anchors.verticalCenter: parent.verticalCenter
                text: msg.searchHit ? (msg.inThread ? qsTr("Show in thread") : qsTr("Show in chat"))
                      : msg.inThread ? qsTr("In a thread")
                      : msg.replyCount > 0 ? (msg.replyCount === 1 ? qsTr("1 reply") : qsTr("%1 replies").arg(msg.replyCount)) : qsTr("Reply")
                font.pixelSize: theme.smallTextSize
                color: theme.link
            }
        }
    }
}
