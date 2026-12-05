import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import OmaTeams
import Omawarp

// The window: the chat list, the open chat and an open thread side by side when there is room,
// one at a time (with back buttons) when the window is narrow. Drawn in the Omarchy theme, which
// the window hands to every control through its font and palette.
QQC2.ApplicationWindow {
    id: root
    title: backend.unreadCount > 0 ? "(" + backend.unreadCount + ") OmaTeams" : "OmaTeams"
    // The starting size is set once, before the window shows: a binding to the text size would put
    // it back whenever the theme changes (Hyprland's rounding arrives just after the window opens),
    // shrinking what is drawn inside the tile Hyprland gave the window.
    minimumWidth: theme.textSize * 28
    minimumHeight: theme.textSize * 26
    Component.onCompleted: {
        width = theme.textSize * 84
        height = theme.textSize * 54
        awaitSize()
        visible = true
        restoreLastOpen()
    }

    // Until the compositor gives the window its size, only the background is drawn. The first frames
    // are drawn at the starting size, and Hyprland stretches them to fill the tile until one at the
    // tile's size comes (about a quarter of a second at start-up); a stretched plain color shows
    // nothing. The interface comes with the first change of size, or after a moment when none comes
    // (a floating window keeps the starting size).
    property bool sized: true
    function awaitSize() {
        sized = false
        sizeFallback.restart()
    }
    onWidthChanged: if (!sized) sized = true
    onHeightChanged: if (!sized) sized = true
    Timer { id: sizeFallback; interval: 300; onTriggered: root.sized = true }
    Binding { target: root.contentItem; property: "visible"; value: root.sized }

    // The conversation and channel thread open when the app was last used come back at start-up,
    // from the cache, before the connection is up (their messages are fetched once it is). One that
    // is no longer known (left, hidden) is not reopened.
    function restoreLastOpen() {
        const id = preferences.lastConversation
        if (id === "" || !backend.hasConversation(id)) return
        const thread = preferences.lastThread
        backend.selectConversation(id)
        depth = 1
        if (thread !== "") {
            backend.openThread(thread)
            depth = 2
        }
    }
    color: theme.background

    font.family: theme.font
    font.pixelSize: theme.textSize
    palette.window: theme.background
    palette.windowText: theme.text
    palette.base: theme.panel
    palette.alternateBase: theme.raised
    palette.text: theme.text
    palette.button: theme.raised
    palette.buttonText: theme.text
    palette.brightText: theme.text
    palette.highlight: theme.accent
    palette.highlightedText: theme.accentForeground
    palette.placeholderText: theme.faint
    palette.toolTipBase: theme.raised
    palette.toolTipText: theme.text
    palette.link: theme.link
    palette.light: theme.raised
    palette.midlight: theme.hover
    palette.mid: theme.line
    palette.dark: theme.faint
    palette.shadow: "black"

    // Keyboard shortcuts: OmaTeams' own here, the ones every window has from omawarp below
    // (CommandPalette: Ctrl+P, F1 and Ctrl+? for the key list, Ctrl+W, Ctrl+Q; GoTo: Ctrl+G;
    // NumberKeys: Ctrl+1 to Ctrl+9 for the tabs, Alt+1 to Alt+9 for the rows on screen). Keep `keys`'
    // groups below in step with them.
    Shortcut { sequence: "Ctrl+K"; onActivated: root.focusSearch() }
    Shortcut { sequence: "Ctrl+N"; onActivated: if (backend.state === Backend.Connected) root.newChat() }
    Shortcut { sequence: "Ctrl+F"; enabled: root.signedIn && backend.currentConversationId !== ""; onActivated: chatPage.startSearch() }

    // The command palette and Ctrl+G "Go to chat": omawarp's Picker, as OmaBraids' and omaci's. One card
    // for both, over the window (it is an item filling it), and the key list over it.
    Picker { id: picker; objectName: "picker"; z: 1000 }
    Help { id: help; objectName: "help"; z: 1001 }
    // omawarp's CommandPalette (its decisions/command-palette.md): the palette lists OmaTeams' commands
    // (paletteCommands) and then every window's (Go to chat, the tabs, scrolling, the key list, close,
    // quit); the key list shows the window's keys and OmaTeams' groups.
    CommandPalette {
        id: keys
        picker: picker
        help: help
        goTo: goTo
        numbers: numbers
        title: qsTr("Run a command")
        enabled: root.signedIn
        commands: root.paletteCommands
        leftKeys: [
            { group: qsTr("Chats"), keys: [["Ctrl+K", qsTr("search chats and messages")], ["Ctrl+N", qsTr("new chat")],
                                           ["Ctrl+F", qsTr("find in this chat")], ["Esc", qsTr("close the search")]] }
        ]
        rightKeys: [
            { group: qsTr("Message box"), keys: [["Enter", qsTr("send")], ["Shift+Enter", qsTr("new line")],
                                                 ["Ctrl+Shift+C", qsTr("code block")], ["Ctrl+V", qsTr("paste a picture as an attachment")],
                                                 ["Tab", qsTr("the @mention offered")], ["Esc", qsTr("drop the attachments")]] },
            { group: qsTr("Pictures"), keys: [["+ -", qsTr("zoom in and out")], ["0", qsTr("fit the window")], ["Esc", qsTr("close")]] }
        ]
    }
    // omawarp's NumberKeys (its decisions/number-keys.md): Ctrl+1 to Ctrl+4 show the tabs, Alt+1 to
    // Alt+9 open that row on screen of the list the sidebar shows.
    NumberKeys {
        id: numbers
        tabNames: ["chats", "teams", "calendar", "activity"]
        enabled: root.signedIn
        onTabPicked: (n) => root.selectTab(n - 1)
        onItemPicked: (n) => { if (root.showList) conversations.pickRow(n, numbers) }
    }
    // Ctrl+G is omawarp's GoTo (its decisions/go-to-list.md), off before signing in. Backend makes the
    // list on request (goToTargets in models.cpp): as it opens, and again whenever the chats or channels
    // change while it is open.
    GoTo {
        id: goTo
        picker: picker
        title: qsTr("Go to chat")
        command: qsTr("Go to chat")
        glyph: "chats"
        enabled: root.signedIn
        function refresh() { goTo.items = backend.goToTargets() }
        onOpening: refresh()
        onPicked: (item) => {
            backend.selectConversation(item.id, item.name)
            root.openChat()
        }
    }
    component FollowTargets: Connections {
        function onModelReset() { goTo.refresh() }
        function onRowsInserted() { goTo.refresh() }
        function onRowsRemoved() { goTo.refresh() }
        function onRowsMoved() { goTo.refresh() }
        function onDataChanged() { goTo.refresh() }
        function onLayoutChanged() { goTo.refresh() }
    }
    FollowTargets { target: goTo.isOpen ? backend.conversations : null }
    FollowTargets { target: goTo.isOpen ? backend.channels : null }
    // OmaTeams' own commands, with their keys (written as omawarp's palette writes them, "ctrl+n"),
    // asked each time the palette opens: what is offered depends on the moment (connected, a chat open,
    // a call on), and what does not apply is left out. CommandPalette adds every window's after them.
    function paletteCommands() {
        const connected = backend.state === Backend.Connected
        const chatOpen = backend.currentConversationId !== ""
        const list = []
        const add = (name, glyph, key, run, when) => { if (when === undefined || when) list.push({ name: name, glyph: glyph, key: key, run: run }) }
        add(qsTr("New chat"), "new-chat", "ctrl+n", () => root.newChat(), connected)
        add(qsTr("Search chats and messages"), "search", "ctrl+k", () => root.focusSearch())
        add(qsTr("Find in this chat"), "search", "ctrl+f", () => chatPage.startSearch(), chatOpen)
        add(qsTr("Call"), "call", "", () => backend.startNativeCall(), chatOpen && backend.canNativeCall && !backend.nativeCallActive)
        add(qsTr("Video call"), "video", "", () => backend.startNativeVideoCall(), chatOpen && backend.canNativeCall && !backend.nativeCallActive)
        add(backend.keepFullHistory ? qsTr("Stop keeping full history of this chat") : qsTr("Keep full history of this chat"), "refresh", "",
            () => backend.setKeepFullHistory(!backend.keepFullHistory), chatOpen)
        add(qsTr("Rename chat…"), "edit", "", () => root.renameChat(backend.currentConversationId, backend.currentConversationTitle), chatOpen && chatPage.groupChat)
        add(qsTr("Leave chat"), "leave", "", () => root.confirmLeave(backend.currentConversationId, backend.currentConversationTitle), chatOpen && chatPage.groupChat)
        add(qsTr("Mark all activity read"), "check", "", () => backend.markActivityRead(), backend.activityUnread > 0)
        add(backend.unreadOnly ? qsTr("Show all chats") : qsTr("Show unread chats only"), "filter", "", () => { backend.unreadOnly = !backend.unreadOnly })
        add(qsTr("New meeting…"), "calendar", "", () => root.newMeeting(), connected)
        for (const s of [["Available", qsTr("Available")], ["Busy", qsTr("Busy")], ["DoNotDisturb", qsTr("Do not disturb")],
                         ["BeRightBack", qsTr("Be right back")], ["Away", qsTr("Away")], ["Offline", qsTr("Appear offline")]])
            add(qsTr("Set status: %1").arg(s[1]), "person", "", () => backend.setMyAvailability(s[0]), connected)
        add(qsTr("Status message…"), "edit", "", () => root.editStatusMessage(), connected)
        add(qsTr("Refresh"), "refresh", "", () => backend.refresh())
        add(qsTr("Settings…"), "settings", "", () => root.showSettings())
        add(desktop.startAtLogin ? qsTr("Don't start at login") : qsTr("Start at login"), "power", "", () => { desktop.startAtLogin = !desktop.startAtLogin })
        add(qsTr("Test call"), "call", "", () => backend.startNativeTestCall(), !backend.nativeCallActive)
        add(qsTr("Sign out"), "sign-out", "", () => backend.logout())
        return list
    }

    // The cached chat list shows from the start, while the app connects; the login page only
    // without a session (Backend.loginPageShown, connection.h).
    readonly property bool signedIn: !backend.loginPageShown
    // Animated emoji play only while the window is in front: in the background nothing keeps it drawing.
    property bool animate: Qt.application.state === Qt.ApplicationActive && visible

    // Which column a narrow window shows: 0 the list, 1 the chat, 2 the thread.
    property int depth: 0
    readonly property bool threadOpen: backend.currentThreadId !== ""
    readonly property real listWidth: theme.textSize * 25
    readonly property real chatMinWidth: theme.textSize * 32
    // The thread column: as last dragged (kept in the preferences, so it survives closing the thread
    // and the app), else the default; never narrower than its minimum. While a drag runs, its width.
    readonly property real minThreadWidth: theme.textSize * 22
    property real draggedThreadWidth: 0
    readonly property real threadWidth: Math.max(minThreadWidth, draggedThreadWidth > 0 ? draggedThreadWidth
                                                 : preferences.threadWidth > 0 ? preferences.threadWidth : theme.textSize * 32)
    // Dragging leaves the chat at least its minimum.
    function dragThread(width) {
        draggedThreadWidth = Math.max(minThreadWidth, Math.min(width, root.width - listWidth - chatMinWidth))
    }
    readonly property bool twoColumns: width >= listWidth + chatMinWidth
    readonly property bool threeColumns: width >= listWidth + chatMinWidth + threadWidth
    readonly property bool showThread: threadOpen && depth >= 2
    readonly property bool showList: twoColumns || depth === 0
    readonly property bool showChat: (twoColumns || depth >= 1) && (!showThread || threeColumns)

    function focusSearch() { if (signedIn) { depth = 0; conversations.focusSearch() } }
    function selectTab(i) { if (signedIn) { depth = 0; conversations.selectTab(i) } }

    // Called by the chat list after a chat is chosen.
    function openChat() {
        depth = 1
        chatPage.focusComposer()
    }
    // Called by the chat when a channel post's thread is opened.
    function openThread() { depth = 2 }
    function closeThread() { backend.closeThread() }

    // Closing the window only hides it while the tray icon is there (omawarp's Tray, DesktopIntegration);
    // Quit in the tray's menu ends the app.

    LoginPage {
        anchors.fill: parent
        visible: !root.signedIn
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        visible: root.signedIn

        // The session ended while the app ran: the chats stay to be read, and this asks to sign in again.
        // The sign-in window opens only when it is asked for.
        Banner {
            id: sessionBanner
            objectName: "sessionBanner"
            readonly property bool waiting: backend.state === Backend.WaitingForCode
            Layout.fillWidth: true
            Layout.margins: theme.spacing
            visible: backend.sessionEnded
            kind: "warning"
            text: waiting ? qsTr("Sign in in the window that opened. Your chats stay here meanwhile.")
                          : qsTr("Your session has ended. The chats below are from before; sign in again to get new messages.")
            actionText: waiting ? qsTr("Cancel") : qsTr("Sign in again")
            actionGlyph: waiting ? "close" : "sign-in"
            onAction: waiting ? backend.cancelLogin() : backend.startLogin()
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            ConversationsPage {
                id: conversations
                Layout.fillHeight: true
                Layout.fillWidth: !root.twoColumns
                Layout.preferredWidth: root.listWidth
                visible: root.showList
            }
            Divider { vertical: true; Layout.fillHeight: true; visible: root.showList && (root.showChat || root.showThread) }
            Item {
                Layout.fillHeight: true
                Layout.fillWidth: true
                visible: root.showChat
                ChatPage {
                    id: chatPage
                    anchors.fill: parent
                    showBack: !root.twoColumns
                    onBack: root.depth = 0
                }
                // The video of a call covers the chat while it is shown.
                Loader {
                    anchors.fill: parent
                    active: root.callPageShown
                    sourceComponent: CallPage {}
                }
            }
            // Between the chat and the thread: drag it to make the thread wider or narrower.
            Divider {
                objectName: "threadHandle"
                vertical: true
                Layout.fillHeight: true
                visible: root.showChat && root.showThread
                z: 1
                MouseArea {
                    anchors.fill: parent
                    anchors.leftMargin: -4
                    anchors.rightMargin: -4
                    cursorShape: Qt.SplitHCursor
                    property real startX: 0
                    property real startWidth: 0
                    onPressed: mouse => { startX = mapToItem(null, mouse.x, 0).x; startWidth = root.threadWidth }
                    onPositionChanged: mouse => { if (pressed) root.dragThread(startWidth - (mapToItem(null, mouse.x, 0).x - startX)) }
                    onReleased: {
                        if (root.draggedThreadWidth > 0) preferences.threadWidth = root.draggedThreadWidth
                        root.draggedThreadWidth = 0
                    }
                }
            }
            ThreadPage {
                Layout.fillHeight: true
                Layout.fillWidth: !root.threeColumns
                Layout.preferredWidth: root.threadWidth
                visible: root.showThread
            }
        }
    }

    // What the app is doing while it connects, or that it is offline and trying again; gone once the
    // chat list has been fetched. It floats over the bottom-left corner (the chat list's, above the
    // bar at its bottom) instead of taking a row, so nothing moves when it comes and goes.
    Rectangle {
        objectName: "statusBar"
        visible: root.signedIn && backend.connectionStatus !== ""
        z: 5
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.margins: theme.spacing
        anchors.bottomMargin: theme.spacing + (conversations.visible ? conversations.footerHeight : 0)
        width: Math.min(statusText.implicitWidth + theme.spacing * 2, (root.twoColumns ? root.listWidth : parent.width) - theme.spacing * 2)
        height: statusText.implicitHeight + theme.smallSpacing * 2
        radius: theme.radius
        color: theme.panel
        border.width: 1
        border.color: theme.line
        QQC2.Label {
            id: statusText
            objectName: "statusLine"
            anchors.verticalCenter: parent.verticalCenter
            x: theme.spacing
            width: parent.width - theme.spacing * 2
            text: backend.connectionStatus
            color: theme.dim
            font.pixelSize: theme.smallTextSize
            elide: Text.ElideRight
        }
    }

    // The video page covers the chat; opened when video flows either way.
    property bool callPageShown: false
    function showSettings() { settingsDialog.open() }
    function showCallPage() { callPageShown = true }
    function hideCallPage() { callPageShown = false }

    NewChatDialog { id: newChatDialog }
    PersonCard { id: personCard }
    ImageViewer { id: imageViewer }
    // The emoji picker of every React button and of the message box: opened at `anchor`, it
    // calls `callback(key, emoji)` with the pick (EmojiPicker.qml).
    EmojiPicker { id: emojiPicker }
    // `beside`: to the button's side (reactions), else above it (the message box).
    function pickEmoji(anchor, towardStart, callback, beside) { emojiPicker.show(anchor, towardStart, callback, beside) }
    // The button the picker is open at (its message keeps its tools shown meanwhile), or null.
    readonly property var emojiAnchor: emojiPicker.opened ? emojiPicker.parent : null
    NewMeetingDialog { id: newMeetingDialog }
    function showImage(url, remote) { imageViewer.show(url, remote) }
    function showPerson(mri) { if (mri) personCard.show(mri) }

    ModalDialog {
        id: settingsDialog
        objectName: "settingsDialog"
        title: qsTr("Settings")
        showButtons: false
        // Wide enough for the sound row with a file chosen (the file, play, Choose a file…, None and
        // Default in one line, omawarp's SoundSetting), which can't get narrower.
        preferredWidth: theme.textSize * 44
        ColumnLayout {
            anchors.fill: parent
            spacing: theme.largeSpacing
            SettingsPage { Layout.fillWidth: true }
            TextButton { Layout.alignment: Qt.AlignRight; text: qsTr("Close"); onClicked: settingsDialog.close() }
        }
    }

    ModalDialog {
        id: editDialog
        property string messageId
        title: qsTr("Edit message")
        acceptText: qsTr("Save")
        preferredWidth: theme.textSize * 36
        TextBox {
            id: editText
            anchors.fill: parent
            implicitHeight: theme.textSize * 8
            Keys.onReturnPressed: event => {
                if (event.modifiers & Qt.ShiftModifier) event.accepted = false
                else editDialog.accept()
            }
        }
        onAccepted: backend.editMessage(messageId, editText.text)
    }

    ModalDialog {
        id: deleteDialog
        property string messageId
        title: qsTr("Delete the message?")
        subtitle: qsTr("It will be deleted for everyone.")
        acceptText: qsTr("Delete")
        destructive: true
        onAccepted: backend.deleteMessage(messageId)
    }

    ModalDialog {
        id: statusMessageDialog
        title: qsTr("Status message")
        subtitle: qsTr("Others see it next to your name. Empty to remove it.")
        acceptText: qsTr("Save")
        InputField {
            id: statusMessageText
            anchors.fill: parent
            placeholderText: qsTr("E.g. On holiday until Monday")
            onAccepted: statusMessageDialog.accept()
        }
        onAccepted: backend.setStatusMessage(statusMessageText.text)
    }

    ModalDialog {
        id: renameDialog
        property string chatId
        title: qsTr("Rename chat")
        acceptText: qsTr("Save")
        InputField {
            id: renameText
            anchors.fill: parent
            placeholderText: qsTr("Chat name")
            onAccepted: renameDialog.accept()
        }
        onAccepted: backend.renameChat(chatId, renameText.text)
    }
    ModalDialog {
        id: leaveDialog
        property string chatId
        title: qsTr("Leave the chat?")
        subtitle: qsTr("You will no longer receive this chat's messages.")
        acceptText: qsTr("Leave")
        destructive: true
        onAccepted: backend.leaveChat(chatId)
    }
    function renameChat(id, title) { renameDialog.chatId = id; renameText.text = title; renameDialog.open(); renameText.forceActiveFocus(); renameText.selectAll() }
    function confirmLeave(id, title) { leaveDialog.chatId = id; leaveDialog.title = qsTr("Leave \"%1\"?").arg(title); leaveDialog.open() }
    function addPeople(id) { newChatDialog.addToChat = id; newChatDialog.open() }
    function newMeeting() { newMeetingDialog.open() }

    function editStatusMessage() {
        statusMessageDialog.open()
        statusMessageText.forceActiveFocus()
    }
    function newChat() { newChatDialog.addToChat = ""; newChatDialog.open() }
    function editMessage(id, text) {
        editDialog.messageId = id
        editText.text = text
        editDialog.open()
        editText.forceActiveFocus()
    }
    function confirmDelete(id) {
        deleteDialog.messageId = id
        deleteDialog.open()
    }

    Connections {
        target: backend
        function onConnectionChanged() { if (backend.loginPageShown) root.depth = 0 }
        function onCurrentThreadChanged() {
            if (backend.currentThreadId === "" && root.depth > 1) root.depth = 1
            preferences.lastThread = backend.currentThreadId
        }
        // Kept for the next start (restoreLastOpen).
        function onCurrentConversationChanged() { preferences.lastConversation = backend.currentConversationId }
        function onOpenConversationRequested(id) {
            root.show()
            root.raise()
            root.requestActivate()
            backend.selectConversation(id)
            root.openChat()
        }
        function onNativeCallChanged() {
            if (!backend.nativeCallActive) root.hideCallPage()
            else if (backend.remoteVideo || backend.cameraOn || backend.remoteShare) root.showCallPage()
        }
    }

    // A call: its state, and answer, mute, camera, screen, video, chat and hang up.
    footer: Rectangle {
        visible: backend.nativeCallActive || backend.nativeCallState !== ""
        implicitHeight: visible ? callBar.implicitHeight + theme.spacing * 2 : 0
        color: theme.panel
        Divider { anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top }
        RowLayout {
            id: callBar
            anchors.fill: parent
            anchors.leftMargin: theme.largeSpacing
            anchors.rightMargin: theme.spacing
            spacing: theme.smallSpacing
            Glyph { name: "call"; color: theme.ok }
            QQC2.Label { Layout.fillWidth: true; text: backend.nativeCallState; elide: Text.ElideRight }
            // A call that is over: why it ended stays (a failure) until closed here.
            IconButton {
                objectName: "dismissCallState"
                visible: !backend.nativeCallActive && !backend.nativeCallIncoming
                glyph: "close"
                tip: qsTr("Dismiss")
                onClicked: backend.dismissNativeCallState()
            }
            TextButton {
                visible: backend.nativeCallIncoming
                glyph: "call"
                text: qsTr("Reply")
                primary: true
                onClicked: backend.acceptNativeCall()
            }
            TextButton {
                visible: backend.nativeCallIncoming
                glyph: "hang-up"
                text: qsTr("Decline")
                tint: theme.bad
                onClicked: backend.rejectNativeCall()
            }
            IconButton {
                id: muteButton
                visible: backend.nativeCallActive && !backend.nativeCallIncoming
                checkable: true
                glyph: checked ? "mic-off" : "mic"
                tip: checked ? qsTr("Unmute") : qsTr("Mute")
                onToggled: backend.muteNativeCall(checked)
            }
            IconButton {
                visible: backend.nativeCallActive && !backend.nativeCallIncoming
                glyph: backend.cameraOn ? "camera" : "camera-off"
                checked: backend.cameraOn
                tip: backend.cameraOn ? qsTr("Camera off") : qsTr("Camera")
                onClicked: backend.setCameraEnabled(!backend.cameraOn)
            }
            IconButton {
                visible: backend.nativeCallActive && !backend.nativeCallIncoming
                glyph: backend.sharingOn ? "stop" : "screen"
                checked: backend.sharingOn
                tip: backend.sharingOn ? qsTr("Stop sharing") : qsTr("Share screen")
                onClicked: backend.sharingOn ? backend.stopScreenShare() : backend.startScreenShare()
            }
            TextButton {
                visible: backend.nativeCallActive && !backend.nativeCallIncoming
                flat: true
                glyph: root.callPageShown ? "chats" : "video"
                text: root.callPageShown ? qsTr("Back to chat") : qsTr("Video")
                onClicked: root.callPageShown ? root.hideCallPage() : root.showCallPage()
            }
            TextButton {
                visible: backend.nativeCallActive && !backend.nativeCallIncoming && backend.callChatId !== ""
                flat: true
                glyph: "chat"
                text: qsTr("Chat")
                onClicked: {
                    root.hideCallPage()
                    backend.selectConversation(backend.callChatId, backend.callChatTitle)
                    root.openChat()
                }
            }
            TextButton {
                visible: backend.nativeCallActive && !backend.nativeCallIncoming
                glyph: "hang-up"
                text: qsTr("Hang up")
                tint: theme.bad
                onClicked: { muteButton.checked = false; backend.hangUpNativeCall() }
            }
        }
    }
}
