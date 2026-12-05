import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import OmaTeams
import Omawarp
import "Icons.js" as Icons

// The open chat or channel: its messages, newest at the bottom, and the box to write in.
Item {
    id: page
    objectName: "chat"
    readonly property var app: QQC2.ApplicationWindow.window
    property bool showBack: false
    signal back()

    readonly property bool groupChat: !backend.currentIsChannel && backend.currentMembers.length >= 2 && !backend.currentChatRemoved
    // Search inside this chat: a field above the messages, Ctrl+F.
    property bool searching: false
    onSearchingChanged: if (!searching) backend.chatFilter = ""
    function startSearch() { searching = true; chatSearch.forceActiveFocus() }
    function focusComposer() { composer.focusInput() }
    // A quote waits in the chat it was picked in: another chat drops it.
    readonly property string conversationId: backend.currentConversationId
    onConversationIdChanged: { backend.clearQuote(); notice = "" }
    // A line under the title for a few seconds: an Activity entry's message is not saved here.
    property string notice: ""
    Timer { id: noticeTimer; interval: 6000; onTriggered: page.notice = "" }

    // Jumping to a message (a Ctrl+F hit's "Show in chat"): the view scrolls to it once the
    // stretch around it is loaded, and it is outlined for a moment.
    property string highlightedId: ""
    Timer { id: highlightTimer; interval: 3000; onTriggered: page.highlightedId = "" } // MessageBubble's glow takes 2.5 s
    // While a jump settles (1.5 s, or until the reader scrolls), the view first sits at the newest end
    // of the stretch loaded: no page is loaded at either end and nothing pulls it back to the newest
    // (both took it away from the message). Rows that change size meanwhile (a picture not
    // downloaded yet) would move the message off center: each change of the content's height puts
    // it back straight away (Qt.callLater), rather than with a visible scroll at the end.
    property string settlingId: ""
    function stopSettling() {
        page.settlingId = ""
        settleTimer.stop()
        jumpScroll.stop()
        page.wideLayout(false)
    }
    function keepSettling() {
        if (page.settlingId !== "" && !jumpScroll.running) page.centerOn(page.settlingId, false)
    }
    // With `animate`, a message within three screens is scrolled to (an ease-out of 300 ms); farther,
    // or without, it snaps. The list only knows the place of the rows it has made, and guesses the
    // rest from their average height: a scroll worked out on guesses started from a stretch that was
    // not the one shown, or ended away from the message and was put right with a jump. So for the
    // scroll every row within three screens is made first (display margins: made at once, as rows on
    // screen are, and clipped), the scroll is worked out on their real places, and the margins go
    // when it is over.
    function centerOn(messageId, animate) {
        const row = backend.messages.rowOf(messageId)
        if (row < 0) return
        jumpScroll.stop()
        if (animate) {
            page.wideLayout(true)
            if (!messages.itemAtIndex(row)) animate = false // more than three screens away
        }
        const from = messages.contentY
        messages.positionViewAtIndex(row, ListView.Center)
        const to = messages.contentY
        if (!animate || Math.abs(to - from) < 2) {
            page.wideLayout(false)
            return
        }
        messages.contentY = from
        jumpScroll.messageId = messageId
        jumpScroll.from = from
        jumpScroll.to = to
        jumpScroll.start()
    }
    function wideLayout(on) {
        const margin = on ? messages.height * 3 : 0
        if (messages.displayMarginBeginning === margin) return
        messages.displayMarginBeginning = margin
        messages.displayMarginEnd = margin
        if (on) messages.forceLayout()
    }
    NumberAnimation {
        id: jumpScroll
        objectName: "jumpScroll"
        property string messageId: ""
        target: messages
        property: "contentY"
        duration: 300
        easing.type: Easing.OutCubic
        onFinished: page.centerOn(messageId, false) // where it already is, unless a row changed size on the way
    }
    // A jump that replaced the rows (a stretch from the database) or left the search has no place to
    // scroll from: it snaps. Only a message already shown is scrolled to.
    // (Backend replaces the rows and emits jumpedTo in one call: the mark lasts until that is over.)
    property bool rowsReplaced: false
    Connections {
        target: backend.messages
        function onModelReset() {
            page.rowsReplaced = true
            Qt.callLater(() => page.rowsReplaced = false)
        }
    }
    Timer {
        id: settleTimer
        interval: 1500
        // The message is in place already (keepSettling put it back after each change): the end only
        // lets paging and the keep-at-the-newest rule go on. Centering it again here laid the rows out
        // afresh and could move the view by a few pixels, a beat after it had come to rest.
        onTriggered: {
            page.settlingId = ""
            messages.atNewest = messages.atYEnd
            // Settled at an end of the stretch: its next page, as scrolling there would.
            if (backend.chatFilter !== "") return
            if (messages.atYEnd && backend.awayFromNewest) backend.loadNewer()
            else if (messages.atYBeginning) backend.loadOlder()
        }
    }
    Connections {
        target: backend
        function onJumpMissed() {
            page.notice = qsTr("That message is not saved here yet: showing the newest")
            noticeTimer.restart()
        }
        // A reply's quote whose message the database does not have.
        function onQuoteNotKept() {
            page.notice = backend.keepFullHistory ? qsTr("That message is not saved here yet")
                                                  : qsTr("That message is older than what is saved here: Keep full history in the ⋮ menu fetches it")
            noticeTimer.restart()
        }
        function onJumpedTo(messageId, threadId, replyId) {
            const scroll = !page.rowsReplaced && !page.searching
            page.notice = ""
            page.searching = false
            if (threadId !== "") page.app.openThread()
            if (messageId === "") return
            page.highlightedId = messageId
            highlightTimer.restart()
            page.settlingId = messageId
            messages.atNewest = false
            settleTimer.restart()
            Qt.callLater(() => page.centerOn(messageId, scroll))
        }
    }

    Placeholder {
        anchors.centerIn: parent
        width: parent.width - theme.largeSpacing * 4
        visible: backend.currentConversationId === ""
        glyph: "chats"
        text: qsTr("Choose a chat")
        explanation: qsTr("Pick a chat or a channel on the left, or start a new chat with Ctrl+N.")
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        visible: backend.currentConversationId !== ""

        PageHeader {
            objectName: "chatHeader"
            title: backend.currentConversationTitle || qsTr("Chat")
            subtitle: page.notice || backend.fullHistoryStatus
            showBack: page.showBack
            onBack: page.back()
            IconButton {
                glyph: "search"
                tip: qsTr("Search in chat")
                checkable: true
                checked: page.searching
                onClicked: { page.searching = checked; if (checked) chatSearch.forceActiveFocus() }
            }
            IconButton {
                glyph: "call"
                tip: qsTr("Call")
                visible: backend.canNativeCall
                enabled: !backend.nativeCallActive
                onClicked: backend.startNativeCall()
            }
            IconButton {
                glyph: "video"
                tip: qsTr("Video call")
                visible: backend.canNativeCall
                enabled: !backend.nativeCallActive
                onClicked: backend.startNativeVideoCall()
            }
            // Runs the operator's agent command on this chat (agent-command-setting); hidden when none is set.
            IconButton {
                objectName: "askAgentButton"
                glyph: "agent"
                tip: qsTr("Ask agent")
                visible: preferences.agentCommand !== ""
                onClicked: {
                    const error = backend.askAgent(preferences.agentCommand)
                    if (error !== "") { page.notice = error; noticeTimer.restart() }
                }
            }
            IconButton {
                objectName: "chatMoreButton"
                glyph: "menu"
                tip: qsTr("More")
                onClicked: chatMenu.popup()
                PopupMenu {
                    id: chatMenu
                    // Fetches every message into the database, slowly; choosing it again stops (what was kept stays).
                    MenuEntry {
                        objectName: "keepFullHistory"
                        glyph: "history"
                        text: qsTr("Keep full history")
                        marked: backend.keepFullHistory
                        onTriggered: backend.setKeepFullHistory(!backend.keepFullHistory)
                    }
                    MenuEntry { visible: page.groupChat; glyph: "add-person"; text: qsTr("Add people…"); onTriggered: page.app.addPeople(backend.currentConversationId) }
                    MenuEntry { visible: page.groupChat; glyph: "edit"; text: qsTr("Rename chat…"); onTriggered: page.app.renameChat(backend.currentConversationId, backend.currentConversationTitle) }
                    MenuEntry { visible: page.groupChat; glyph: "leave"; text: qsTr("Leave chat"); onTriggered: page.app.confirmLeave(backend.currentConversationId, backend.currentConversationTitle) }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: theme.spacing
            visible: page.searching
            spacing: theme.smallSpacing
            InputField {
                id: chatSearch
                Layout.fillWidth: true
                glyph: "search"
                placeholderText: qsTr("Search in this chat")
                text: backend.chatFilter
                onTextChanged: backend.chatFilter = text
                Keys.onEscapePressed: page.searching = false
            }
            QQC2.Label {
                objectName: "chatHitCount"
                visible: backend.chatFilter !== ""
                text: backend.chatHitCount > messages.count ? qsTr("%1 found, newest %2 shown").arg(backend.chatHitCount).arg(messages.count)
                                                            : qsTr("%1 found").arg(backend.chatHitCount)
                color: theme.dim
            }
            TextButton {
                // The search covers what the database holds: all of it once the full history is kept.
                objectName: "searchKeepFullHistory"
                visible: backend.chatFilter !== "" && !backend.fullHistoryComplete && !backend.keepFullHistory
                flat: true
                glyph: "history"
                text: qsTr("Search older too")
                onClicked: backend.setKeepFullHistory(true)
            }
            IconButton { glyph: "close"; tip: qsTr("Close"); onClicked: page.searching = false }
        }

        ListView {
            id: messages
            objectName: "messageList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: backend.chatFilter !== "" ? backend.chatHits : backend.messages
            // Model rows are newest first: row 0 sits at the bottom, older rows above.
            verticalLayoutDirection: ListView.BottomToTop
            // No highlight gliding after the current row (it kept the window drawing while a row's
            // size changed; nothing here shows a current row).
            highlightFollowsCurrentItem: false
            spacing: theme.spacing
            topMargin: theme.largeSpacing
            bottomMargin: theme.largeSpacing
            boundsBehavior: Flickable.StopAtBounds
            QQC2.ScrollBar.vertical: ThemedScrollBar {}
            WheelScroll { view: messages; lineHeight: theme.textSize * 1.6; onScrolled: page.stopSettling() }
            onContentHeightChanged: if (page.settlingId !== "") Qt.callLater(page.keepSettling)

            // Reaching the oldest row (top of the view) loads the previous page.
            onCountChanged: if (count > 0 && atYBeginning && backend.chatFilter === "" && page.settlingId === "") backend.loadOlder()
            onAtYBeginningChanged: if (atYBeginning && backend.chatFilter === "" && page.settlingId === "") backend.loadOlder()
            // Over the messages, not scrolled with them: back to the newest after a jump.
            TextButton {
                objectName: "jumpToNewest"
                parent: messages
                visible: backend.awayFromNewest && backend.chatFilter === ""
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: theme.largeSpacing
                primary: true
                glyph: "chevron-down"
                text: qsTr("Jump to newest")
                onClicked: backend.jumpToNewest()
            }

            // At the newest message when the list gets shorter (the message box grows with its lines):
            // it stays there, instead of the newest sliding under the box.
            property bool atNewest: true
            onMovementStarted: page.stopSettling() // the reader's place wins
            onMovementEnded: atNewest = atYEnd
            onContentYChanged: if (!moving && page.settlingId === "") atNewest = atYEnd
            onHeightChanged: if (atNewest) Qt.callLater(() => { if (messages.atNewest) messages.positionViewAtBeginning() })

            // Showing a stretch of older history (a jump): reaching the bottom loads the next messages.
            onAtYEndChanged: if (atYEnd && backend.awayFromNewest && backend.chatFilter === "" && page.settlingId === "") backend.loadNewer()

            // With BottomToTop the footer sits above the oldest message.
            footer: Item {
                width: ListView.view ? ListView.view.width : 0
                height: backend.loadingOlder ? theme.controlHeight : 0
                Spinner {
                    anchors.centerIn: parent
                    running: backend.loadingOlder
                }
            }

            delegate: MessageBubble {
                id: row
                showThreadLink: backend.currentIsChannel && backend.chatFilter === ""
                searchHit: backend.chatFilter !== ""
                highlighted: page.highlightedId !== "" && row.id === page.highlightedId
                onJumpRequested: messageId => backend.jumpToMessage(messageId)
                onQuoteRequested: messageId => backend.setQuote(messageId)
                onQuoteClicked: messageId => backend.jumpToQuote(messageId, false)
                onThreadRequested: postId => {
                    backend.openThread(postId)
                    page.app.openThread()
                }
            }
        }

        QQC2.Label {
            Layout.fillWidth: true
            Layout.leftMargin: theme.largeSpacing
            visible: backend.typingText.length > 0
            text: backend.typingText
            font.pixelSize: theme.smallTextSize
            color: theme.dim
            elide: Text.ElideRight
        }

        // The service refuses this chat's messages: we are no longer in it (removed, or the chat was recreated).
        Banner {
            Layout.fillWidth: true
            Layout.margins: theme.spacing
            visible: backend.currentChatRemoved
            kind: "warning"
            text: qsTr("You are no longer a member of this chat.")
            actionText: qsTr("Remove from the list")
            actionGlyph: "hide"
            onAction: backend.hideChat(backend.currentConversationId)
        }

        // The message being quoted in the next one (Teams "reply").
        Banner {
            objectName: "quoteBanner"
            Layout.fillWidth: true
            Layout.margins: theme.spacing
            Layout.bottomMargin: 0
            visible: backend.quoteWho !== ""
            textFormat: Text.StyledText
            // The name in bold; both come from Teams, so they are escaped first and show as typed.
            text: "<b>" + Icons.escaped(backend.quoteWho) + "</b>: " + Icons.escaped(backend.quoteText)
            closable: true
            onClosed: backend.clearQuote()
        }
        // Floating over the bottom of the chat, as in Teams: in line with the messages' bubbles (both
        // sides have the writer's picture outside the bubble).
        Composer {
            id: composer
            target: backend.currentConversationId
            Layout.fillWidth: true
            Layout.leftMargin: theme.largeSpacing + theme.avatarSize + theme.spacing
            Layout.rightMargin: theme.largeSpacing + theme.avatarSize + theme.spacing
            Layout.topMargin: theme.smallSpacing
            Layout.bottomMargin: theme.largeSpacing
            // Nothing can be sent before the connection is up: the box waits, and says so.
            enabled: backend.currentConversationId !== "" && !backend.currentChatRemoved && backend.state === Backend.Connected
            // As Teams: "Message in DEVOPS" (a group or a channel), "Message Sean" (one person).
            placeholderText: backend.state !== Backend.Connected ? qsTr("Connecting… you can write once it is connected")
                : backend.currentIsChannel || page.groupChat ? qsTr("Message in %1").arg(backend.currentConversationTitle)
                : qsTr("Message %1").arg(backend.currentConversationTitle)
            onSend: text => backend.sendMessage(text)
        }
    }

    // Drag and drop: the files wait in the composer as attachments until Enter.
    DropTarget {
        anchors.fill: parent
        enabled: backend.currentConversationId !== ""
        onFilesDropped: urls => composer.addFiles(urls)
    }
}
