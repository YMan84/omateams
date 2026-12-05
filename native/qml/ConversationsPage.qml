import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import "Icons.js" as Icons
import Omawarp

// The left column: me and my status, the four tabs (chats, teams and channels, calendar,
// activity), and the list of the chosen tab. Each tab has a list of its own, so a list's model and
// delegate never change under it.
Item {
    id: page
    objectName: "conversations"
    // Nothing of the column draws over the chat beside it.
    clip: true
    readonly property var app: QQC2.ApplicationWindow.window
    // A sidebar, darker than the chat, as Herdr's and omawarp's (theme.chrome). Everything on it takes
    // its shades from palette.window, which passes down: rows, buttons, tabs, the search field, and the
    // rings around the avatars' presence dots, which in the background's color showed as lighter circles.
    palette.window: theme.chrome
    Rectangle { objectName: "sidebarFill"; anchors.fill: parent; color: theme.chrome }

    // The chat search sits behind the search button: shown, it takes the focus; hidden, it is emptied,
    // so the list is never filtered by words out of sight.
    property bool searching: false
    function focusSearch() { selectTab("chats"); searching = true; searchField.forceActiveFocus(); searchField.selectAll() }
    function closeSearch() { searchField.clear(); messageSearch = true; searching = false }
    // The tabs by name, in the order the bar draws them (omawarp's NumberKeys gives Ctrl+1 to Ctrl+4
    // in this order); everything else picks a tab by its name, so the order is said only here and in
    // the bar's Tabs below.
    readonly property var tabNames: ["chats", "activity", "teams", "calendar"]
    readonly property string currentTab: tabNames[tabs.currentIndex] || "chats"
    // A tab by its name, or by its place in the bar.
    function selectTab(tab) {
        const i = typeof tab === "string" ? tabNames.indexOf(tab) : tab
        if (i >= 0 && i < tabNames.length) tabs.currentIndex = i
    }
    // From the line over the bar at the bottom down: what floats over the column's bottom corner (the
    // connection status) sits above it.
    readonly property real footerHeight: height - barDivider.y

    readonly property bool chatsView: currentTab === "chats"
    readonly property bool teamsView: currentTab === "teams"
    readonly property bool calendarView: currentTab === "calendar"
    readonly property bool activityView: currentTab === "activity"
    // Message results instead of chats while searching (the Messages toggle).
    // Searching finds messages first; the Chats button switches to chat names.
    property bool messageSearch: true
    readonly property bool messagesView: chatsView && messageSearch && searchField.text.length >= 1

    function open(id, title) {
        backend.selectConversation(id, title || "")
        app.openChat()
    }
    // Alt+1 to Alt+9 (omawarp's NumberKeys): that row on screen of the list shown (a tab's, or the
    // message search's), as a click on it.
    function pickRow(n, numbers) {
        const view = lists.children[lists.currentIndex]
        const row = numbers.reachable(view)[n - 1]
        const item = row !== undefined ? view.itemAtIndex(row) : null
        if (item) item.clicked()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        QQC2.TabBar {
            id: tabs
            Layout.fillWidth: true
            Layout.topMargin: theme.smallSpacing
            Layout.leftMargin: theme.smallSpacing
            Layout.rightMargin: theme.smallSpacing
            background: Item {}
            // In tabNames' order.
            Tab { text: qsTr("Chat"); glyph: "chats"; count: backend.unreadCount }
            Tab { text: qsTr("Activity"); glyph: "bell"; count: backend.activityUnread }
            Tab { text: qsTr("Teams"); glyph: "teams" }
            Tab { text: qsTr("Calendar"); glyph: "calendar" }
            onCurrentIndexChanged: if (page.tabNames[currentIndex] === "calendar") backend.loadCalendarWeek(backend.calendarWeekOffset)
            // OMATEAMS_START_TAB: a tab's name, or its place in the bar.
            Component.onCompleted: if (backend.startTab !== "") page.selectTab(/^\d+$/.test(backend.startTab) ? Number(backend.startTab) : backend.startTab)
        }
        Divider { Layout.fillWidth: true }

        // Chats: search, unread only, and chats or messages while searching. Shown from the search
        // button, and while "unread only" filters the list.
        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: theme.spacing
            visible: page.chatsView && (page.searching || backend.unreadOnly)
            spacing: theme.smallSpacing
            RowLayout {
                Layout.fillWidth: true
                spacing: theme.smallSpacing
                InputField {
                    id: searchField
                    objectName: "chatSearchField"
                    Layout.fillWidth: true
                    glyph: "search"
                    clearable: true
                    placeholderText: qsTr("Search chats and messages")
                    onTextChanged: { backend.setConversationFilter(text); messageSearchDebounce.restart() }
                    Keys.onEscapePressed: page.closeSearch()
                }
                Timer {
                    id: messageSearchDebounce
                    interval: 300
                    onTriggered: backend.searchMessages(searchField.text)
                }
                IconButton {
                    // Only chats with unread messages.
                    glyph: "filter"
                    tip: qsTr("Unread only")
                    checkable: true
                    checked: backend.unreadOnly
                    onToggled: backend.unreadOnly = checked
                }
            }
            RowLayout {
                visible: searchField.text.length >= 1
                Layout.fillWidth: true
                spacing: theme.smallSpacing
                TextButton {
                    compact: true
                    text: backend.messageResults.length > 0 ? qsTr("Messages (%1)").arg(backend.messageResults.length) : qsTr("Messages")
                    flat: true
                    checked: page.messageSearch
                    onClicked: page.messageSearch = true
                }
                TextButton { compact: true; text: qsTr("Chats"); flat: true; checked: !page.messageSearch; onClicked: page.messageSearch = false }
                Spinner { visible: backend.indexing; running: visible }
                QQC2.Label {
                    Layout.fillWidth: true
                    visible: backend.indexing
                    text: qsTr("reading the other chats…")
                    font.pixelSize: theme.smallTextSize
                    color: theme.dim
                    elide: Text.ElideRight
                }
            }
        }

        // Activity: what to show (chips that wrap onto a second line in a narrow column), and mark
        // all read.
        RowLayout {
            visible: page.activityView
            Layout.fillWidth: true
            Layout.margins: theme.spacing
            spacing: theme.smallSpacing
            Flow {
                Layout.fillWidth: true
                spacing: theme.smallSpacing
                TextButton { compact: true; text: qsTr("All"); flat: true; checked: backend.activityFilter === ""; onClicked: backend.activityFilter = "" }
                TextButton { compact: true; text: qsTr("Mentions"); flat: true; checked: backend.activityFilter === "mention"; onClicked: backend.activityFilter = "mention" }
                TextButton { compact: true; text: qsTr("Replies"); flat: true; checked: backend.activityFilter === "reply"; onClicked: backend.activityFilter = "reply" }
                TextButton { compact: true; text: qsTr("Reactions"); flat: true; checked: backend.activityFilter === "reaction"; onClicked: backend.activityFilter = "reaction" }
            }
            IconButton {
                Layout.alignment: Qt.AlignTop
                objectName: "markAllRead"
                glyph: "check"
                tip: qsTr("Mark all as read")
                enabled: backend.activityUnread > 0
                onClicked: backend.markActivityRead()
            }
        }

        // Calendar: the week shown, and a new meeting.
        RowLayout {
            visible: page.calendarView
            Layout.fillWidth: true
            Layout.margins: theme.spacing
            spacing: 0
            IconButton { glyph: "chevron-left"; tip: qsTr("Previous week"); onClicked: backend.loadCalendarWeek(backend.calendarWeekOffset - 1) }
            QQC2.Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: backend.calendarTitle
                font.bold: true
                elide: Text.ElideRight
            }
            IconButton { glyph: "chevron-right"; tip: qsTr("Next week"); onClicked: backend.loadCalendarWeek(backend.calendarWeekOffset + 1) }
            TextButton { text: qsTr("Today"); flat: true; enabled: backend.calendarWeekOffset !== 0; onClicked: backend.loadCalendarWeek(0) }
            IconButton { glyph: "add"; tip: qsTr("New meeting"); onClicked: page.app.newMeeting() }
        }

        StackLayout {
            id: lists
            Layout.fillWidth: true
            Layout.fillHeight: true
            // The lists below, in their own order (not the bar's), then the message search's.
            currentIndex: page.messagesView ? 4 : ["chats", "teams", "calendar", "activity"].indexOf(page.currentTab)

            ThemedList {
                id: chatList
                objectName: "chatList"
                model: backend.filteredConversations
                // Searching or "unread only" finding nothing is no error: the last error is only told
                // when there are no chats at all.
                readonly property bool filtering: searchField.text.length > 0 || backend.unreadOnly
                emptyText: filtering ? qsTr("No chats found") : (backend.errorMessage ? qsTr("Error") : qsTr("No chats"))
                emptyExplanation: filtering ? "" : (backend.errorMessage || backend.statusMessage)
                delegate: ChatRow {}
            }
            ThemedList {
                objectName: "channelList"
                model: backend.channels
                emptyText: backend.errorMessage ? qsTr("Error") : qsTr("No teams")
                emptyExplanation: backend.errorMessage || backend.statusMessage
                section.property: "team"
                section.delegate: SectionHeader {}
                delegate: ListRow {
                    id: channel
                    required property string id
                    required property string name
                    required property bool unread
                    readonly property bool inChats: backend.channelsInChats.indexOf(id) >= 0
                    function toggleInChats() { backend.setChannelInChats(id, !inChats) }
                    highlighted: id === backend.currentConversationId
                    leftPadding: theme.largeSpacing * 1.5
                    onClicked: page.open(id)
                    // Right click (or a long press): show the channel among the chats too.
                    TapHandler { acceptedButtons: Qt.RightButton; onTapped: channelMenu.popup() }
                    TapHandler { acceptedDevices: PointerDevice.TouchScreen; onLongPressed: channelMenu.popup() }
                    PopupMenu {
                        id: channelMenu
                        MenuEntry {
                            text: qsTr("Show in Chat list")
                            marked: channel.inChats
                            onTriggered: channel.toggleInChats()
                        }
                    }
                    contentItem: RowLayout {
                        spacing: theme.spacing
                        Glyph { name: channel.inChats ? "pin" : "chat"; size: theme.smallTextSize; color: channel.inChats ? theme.accent : theme.faint }
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: channel.name
                            font.bold: channel.unread
                            color: channel.unread ? theme.text : theme.dim
                            elide: Text.ElideRight
                        }
                        UnreadDot { visible: channel.unread }
                    }
                }
            }
            ThemedList {
                model: backend.calendar
                emptyText: backend.errorMessage ? qsTr("Error") : qsTr("No events this week")
                emptyExplanation: backend.errorMessage || backend.statusMessage
                section.property: "day"
                section.delegate: SectionHeader {}
                delegate: ListRow {
                    id: event
                    required property string subject
                    required property string timeRange
                    required property string location
                    required property string organizer
                    required property string chatId
                    required property bool online
                    required property bool now
                    required property string showAs
                    required property string joinUrl
                    required property string iCalUid
                    required property string myResponse
                    // Teams meetings open their chat; other events only show their details.
                    hoverEnabled: chatId !== ""
                    highlighted: chatId !== "" && chatId === backend.currentConversationId
                    onClicked: if (chatId !== "") page.open(chatId, subject)
                    contentItem: RowLayout {
                        spacing: theme.spacing
                        Rectangle {
                            // Color bar: like Teams, stronger for busy, faded for tentative or free.
                            Layout.fillHeight: true
                            Layout.preferredWidth: 3
                            radius: 1.5
                            color: event.now ? theme.ok : theme.accent
                            opacity: event.showAs === "Busy" || event.showAs === "Oof" ? 1.0 : 0.4
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            QQC2.Label {
                                Layout.fillWidth: true
                                text: event.subject || qsTr("(no title)")
                                font.bold: true
                                elide: Text.ElideRight
                            }
                            QQC2.Label {
                                Layout.fillWidth: true
                                text: [event.timeRange, event.location, event.organizer].filter(s => s).join("  ·  ")
                                font.pixelSize: theme.smallTextSize
                                color: theme.dim
                                elide: Text.ElideRight
                            }
                        }
                        TextButton {
                            visible: event.joinUrl !== ""
                            glyph: "video"
                            text: qsTr("Join")
                            // Meetings open in the Teams web call window.
                            onClicked: backend.joinMeeting(event.joinUrl)
                        }
                    }
                }
            }
            ThemedList {
                objectName: "activityList"
                model: backend.activity
                emptyText: backend.errorMessage ? qsTr("Error") : qsTr("No activity")
                emptyExplanation: backend.errorMessage || backend.statusMessage
                delegate: ListRow {
                    id: act
                    required property string who
                    required property string whoMri
                    required property string what
                    required property string preview
                    required property string where
                    required property string threadId
                    required property var timestamp
                    required property bool read
                    required property string id
                    // Its chat opened at the message it is about, then read here and in Teams (each
                    // entry has its own read flag).
                    onClicked: {
                        const entry = act.id
                        if (threadId !== "") page.open(threadId, who)
                        backend.openActivityItem(entry)
                    }
                    contentItem: RowLayout {
                        spacing: theme.spacing
                        PresenceAvatar {
                            objectName: "sidebarAvatar"
                            Layout.preferredWidth: theme.avatarSize
                            Layout.preferredHeight: theme.avatarSize
                            name: act.who
                            mri: act.whoMri
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            RowLayout {
                                Layout.fillWidth: true
                                QQC2.Label {
                                    Layout.fillWidth: true
                                    text: act.who + " " + act.what + (act.where ? " · " + act.where : "")
                                    font.bold: !act.read
                                    elide: Text.ElideRight
                                }
                                QQC2.Label {
                                    text: Icons.shortTime(act.timestamp, Qt.locale())
                                    font.pixelSize: theme.smallTextSize
                                    color: theme.dim
                                }
                            }
                            QQC2.Label {
                                Layout.fillWidth: true
                                text: act.preview
                                visible: text.length > 0
                                font.pixelSize: theme.smallTextSize
                                color: theme.dim
                                elide: Text.ElideRight
                                maximumLineCount: 1
                            }
                        }
                    }
                }
            }
            ThemedList {
                objectName: "messageResults"
                model: page.messagesView ? backend.messageResults : []
                emptyText: qsTr("No messages found")
                delegate: ListRow {
                    id: hit
                    required property var modelData
                    onClicked: page.open(modelData.conversationId, modelData.title)
                    contentItem: RowLayout {
                        spacing: theme.spacing
                        PresenceAvatar {
                            objectName: "sidebarAvatar"
                            Layout.preferredWidth: theme.avatarSize
                            Layout.preferredHeight: theme.avatarSize
                            name: hit.modelData.who
                            mri: hit.modelData.fromMri
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            RowLayout {
                                Layout.fillWidth: true
                                QQC2.Label {
                                    Layout.fillWidth: true
                                    text: hit.modelData.who + (hit.modelData.title && hit.modelData.title !== hit.modelData.who ? " · " + hit.modelData.title : "")
                                    elide: Text.ElideRight
                                }
                                QQC2.Label { text: Icons.shortTime(hit.modelData.timestamp, Qt.locale()); font.pixelSize: theme.smallTextSize; color: theme.dim }
                            }
                            QQC2.Label {
                                Layout.fillWidth: true
                                text: hit.modelData.text
                                font.pixelSize: theme.smallTextSize
                                color: theme.dim
                                elide: Text.ElideRight
                                maximumLineCount: 2
                                wrapMode: Text.Wrap
                            }
                        }
                    }
                }
            }
        }

        // At the bottom, under the list: me (picture, name and status; click to change the status),
        // new chat, search, refresh and the menu. The search field it opens stays at the top, over
        // the list of what it finds.
        Divider { id: barDivider; Layout.fillWidth: true }
        RowLayout {
            objectName: "sidebarBar"
            Layout.fillWidth: true
            Layout.margins: theme.smallSpacing
            spacing: 0
            ListRow {
                id: me
                Layout.fillWidth: true
                readonly property string presence: { backend.presenceRevision; return backend.presenceOf(backend.selfMriValue) }
                readonly property var labels: ({
                    "Available": qsTr("Available"), "AvailableIdle": qsTr("Available"), "Busy": qsTr("Busy"), "BusyIdle": qsTr("Busy"),
                    "DoNotDisturb": qsTr("Do not disturb"), "Presenting": qsTr("Presenting"), "InACall": qsTr("In a call"),
                    "InAConferenceCall": qsTr("In a meeting"), "BeRightBack": qsTr("Be right back"), "Away": qsTr("Away"), "Offline": "Offline"
                })
                onClicked: statusMenu.open()
                contentItem: RowLayout {
                    spacing: theme.spacing
                    PresenceAvatar {
                        objectName: "sidebarAvatar"
                        Layout.preferredWidth: theme.avatarSize
                        Layout.preferredHeight: theme.avatarSize
                        name: backend.selfDisplayName
                        mri: backend.selfMriValue
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        QQC2.Label { Layout.fillWidth: true; text: backend.selfDisplayName; font.bold: true; elide: Text.ElideRight }
                        RowLayout {
                            spacing: theme.smallSpacing
                            QQC2.Label {
                                Layout.fillWidth: true
                                text: me.labels[me.presence] || qsTr("Set status")
                                font.pixelSize: theme.smallTextSize
                                color: theme.dim
                                elide: Text.ElideRight
                            }
                            Glyph { name: "chevron-down"; size: theme.smallTextSize - 2; color: theme.faint }
                        }
                    }
                }
                PopupMenu {
                    id: statusMenu
                    // Above the bar, from its left edge (not at the pointer, which is low in the window).
                    x: 0
                    y: -height - parent.y - theme.smallSpacing
                    Repeater {
                        model: [["Available", qsTr("Available")], ["Busy", qsTr("Busy")], ["DoNotDisturb", qsTr("Do not disturb")],
                                ["BeRightBack", qsTr("Be right back")], ["Away", qsTr("Away")], ["Offline", qsTr("Appear offline")]]
                        delegate: MenuEntry {
                            required property var modelData
                            text: modelData[1]
                            marked: me.presence === modelData[0]
                            onTriggered: backend.setMyAvailability(modelData[0])
                        }
                    }
                    MenuLine {}
                    MenuEntry {
                        glyph: "edit"
                        text: qsTr("Status message…")
                        onTriggered: page.app.editStatusMessage()
                    }
                }
            }
            IconButton { glyph: "new-chat"; tip: qsTr("New chat"); onClicked: page.app.newChat() }
            IconButton {
                objectName: "searchButton"
                glyph: "search"
                tip: qsTr("Search chats and messages")
                checked: page.searching && page.chatsView
                onClicked: page.searching && page.chatsView ? page.closeSearch() : page.focusSearch()
            }
            IconButton { glyph: "refresh"; tip: qsTr("Refresh"); onClicked: backend.refresh() }
            IconButton {
                objectName: "moreButton"
                glyph: "menu"
                tip: qsTr("More")
                onClicked: moreMenu.open()
                PopupMenu {
                    id: moreMenu
                    // Above the bar (its top, not the button's, which sits lower), its right edge on the button's.
                    x: parent.width - width
                    y: -height - parent.y - theme.smallSpacing
                    MenuEntry { glyph: "call"; text: qsTr("Test call"); enabled: !backend.nativeCallActive; onTriggered: backend.startNativeTestCall() }
                    MenuEntry {
                        text: qsTr("Start at login")
                        marked: desktop.startAtLogin
                        onTriggered: desktop.startAtLogin = !desktop.startAtLogin
                    }
                    MenuEntry { glyph: "settings"; text: qsTr("Settings…"); onTriggered: page.app.showSettings() }
                    MenuLine {}
                    MenuEntry {
                        glyph: "sign-out"
                        text: qsTr("Sign out") + (backend.selfDisplayName ? " (" + backend.selfDisplayName + ")" : "")
                        onTriggered: backend.logout()
                    }
                }
            }
        }
    }

    // A chat in the list: picture, title, last message, time, pinned, muted and unread marks. Right
    // click (or a long press) for pin, mute, hide; group chats also rename, add people and leave.
    component ChatRow: ListRow {
        id: row
        required property string id
        required property string title
        required property string preview
        required property var lastActivity
        required property bool unread
        required property string peer
        required property bool pinned
        required property bool muted
        required property string type
        // A channel chosen in the Teams tab to show among the chats ("Team › Channel").
        readonly property bool channel: type === "channel"

        // Rows move when new messages arrive: follow the id, not the row.
        highlighted: id === backend.currentConversationId
        onClicked: page.open(id)
        TapHandler {
            acceptedButtons: Qt.RightButton
            onTapped: chatMenu.popup()
        }
        TapHandler {
            acceptedDevices: PointerDevice.TouchScreen
            onLongPressed: chatMenu.popup()
        }
        PopupMenu {
            id: chatMenu
            // A channel's row: only taking it back out of the chat list (pinning and muting are for chats).
            MenuEntry { visible: row.channel; glyph: "hide"; text: qsTr("Remove from Chat list"); onTriggered: backend.setChannelInChats(row.id, false) }
            MenuEntry { visible: !row.channel; glyph: "pin"; text: row.pinned ? qsTr("Unpin") : qsTr("Pin"); onTriggered: backend.pinChat(row.id, !row.pinned) }
            MenuEntry { visible: !row.channel; glyph: row.muted ? "bell" : "bell-off"; text: row.muted ? qsTr("Unmute") : qsTr("Mute"); onTriggered: backend.muteChat(row.id, !row.muted) }
            MenuEntry { visible: !row.channel; glyph: "hide"; text: qsTr("Hide"); onTriggered: backend.hideChat(row.id) }
            MenuLine { visible: row.peer === "" && !row.channel }
            MenuEntry { visible: row.peer === "" && !row.channel; glyph: "edit"; text: qsTr("Rename…"); onTriggered: page.app.renameChat(row.id, row.title) }
            MenuEntry { visible: row.peer === "" && !row.channel; glyph: "add-person"; text: qsTr("Add people…"); onTriggered: page.app.addPeople(row.id) }
            MenuEntry { visible: row.peer === "" && !row.channel; glyph: "leave"; text: qsTr("Leave"); onTriggered: page.app.confirmLeave(row.id, row.title) }
        }

        contentItem: RowLayout {
            spacing: theme.spacing
            PresenceAvatar {
                objectName: "sidebarAvatar"
                Layout.preferredWidth: theme.avatarSize
                Layout.preferredHeight: theme.avatarSize
                // A channel's picture is its team's initial.
                name: row.channel ? row.title.split(" › ")[0] : row.title
                mri: row.peer
                ring: row.fill // the row's color, hovered or open too
                MouseArea { anchors.fill: parent; enabled: row.peer !== ""; cursorShape: Qt.PointingHandCursor; onClicked: page.app.showPerson(row.peer) }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1
                RowLayout {
                    Layout.fillWidth: true
                    spacing: theme.smallSpacing
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: row.title
                        font.bold: row.unread
                        elide: Text.ElideRight
                    }
                    Glyph { visible: row.pinned; name: "pin"; size: theme.smallTextSize; color: theme.faint }
                    Glyph { visible: row.muted; name: "bell-off"; size: theme.smallTextSize; color: theme.faint }
                    QQC2.Label {
                        text: Icons.shortTime(row.lastActivity, Qt.locale())
                        font.pixelSize: theme.smallTextSize
                        color: row.unread ? theme.accent : theme.faint
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: theme.smallSpacing
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: row.preview
                        textFormat: Text.PlainText
                        font.pixelSize: theme.smallTextSize
                        color: row.unread ? theme.text : theme.dim
                        elide: Text.ElideRight
                        maximumLineCount: 1
                    }
                    UnreadDot { visible: row.unread }
                }
            }
        }
    }

    component UnreadDot: Rectangle {
        width: Math.round(theme.smallSpacing * 2.5)
        height: width
        radius: width / 2
        color: theme.accent
    }
}
