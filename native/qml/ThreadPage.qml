import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import OmaTeams

// A channel post with its replies, and the box to reply in the thread.
Item {
    id: page
    objectName: "thread"
    readonly property var app: QQC2.ApplicationWindow.window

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
            delegate: MessageBubble {}
        }

        Divider { Layout.fillWidth: true }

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
            Layout.margins: theme.spacing
            enabled: backend.state === Backend.Connected
            placeholderText: backend.state !== Backend.Connected ? qsTr("Connecting… you can write once it is connected")
                : qsTr("Reply (Shift+Enter for a new line)")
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
