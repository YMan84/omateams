import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import OmaTeams

// A channel post with its replies, and the box to reply in the thread.
Item {
    id: page
    objectName: "thread"
    readonly property var app: QQC2.ApplicationWindow.window

    // A Ctrl+F hit that is a reply ("Show in thread"): once the thread is shown, it scrolls to
    // that reply and outlines it for a moment.
    property string highlightedId: ""
    Timer { id: highlightTimer; interval: 2500; onTriggered: page.highlightedId = "" }
    Timer {
        id: scrollTimer
        interval: 50 // after the thread pane is laid out (it may have just been opened)
        onTriggered: {
            const row = backend.thread.rowOf(page.highlightedId)
            if (row >= 0) replies.positionViewAtIndex(row, ListView.Center)
        }
    }
    Connections {
        target: backend
        function onJumpedTo(messageId, threadId, replyId) {
            if (replyId === "") return
            page.highlightedId = replyId
            highlightTimer.restart()
            scrollTimer.restart()
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        PageHeader {
            title: qsTr("Thread")
            subtitle: backend.currentConversationTitle
            IconButton { glyph: "close"; tip: qsTr("Close"); onClicked: page.app.closeThread() }
        }

        ListView {
            id: replies
            objectName: "threadList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: backend.thread
            verticalLayoutDirection: ListView.BottomToTop
            highlightFollowsCurrentItem: false
            spacing: theme.spacing
            topMargin: theme.largeSpacing
            bottomMargin: theme.largeSpacing
            boundsBehavior: Flickable.StopAtBounds
            QQC2.ScrollBar.vertical: ThemedScrollBar {}
            WheelScroll { view: replies }
            delegate: MessageBubble {
                id: row
                highlighted: page.highlightedId !== "" && row.id === page.highlightedId
            }
        }

        // The message being quoted in the next one (Teams "reply").
        Banner {
            Layout.fillWidth: true
            Layout.margins: theme.spacing
            Layout.bottomMargin: 0
            visible: backend.quoteWho !== ""
            textFormat: Text.StyledText
            text: "<b>" + backend.quoteWho + "</b>: " + backend.quoteText
            closable: true
            onClosed: backend.clearQuote()
        }
        Composer {
            id: composer
            target: backend.currentConversationId + "/" + backend.currentThreadId
            Layout.fillWidth: true
            // Floating over the bottom of the thread, as the chat's.
            Layout.leftMargin: theme.largeSpacing
            Layout.rightMargin: theme.largeSpacing
            Layout.topMargin: theme.smallSpacing
            Layout.bottomMargin: theme.largeSpacing
            enabled: backend.state === Backend.Connected
            placeholderText: backend.state !== Backend.Connected ? qsTr("Connecting… you can write once it is connected")
                : qsTr("Reply")
            inThread: true
            onSend: text => backend.sendReply(text)
        }
    }

    // Drag and drop: the files wait in the composer as attachments until Enter.
    DropTarget {
        anchors.fill: parent
        enabled: backend.currentConversationId !== ""
        onFilesDropped: urls => composer.addFiles(urls)
    }
}
