import QtQuick
import QtQuick.Controls as QQC2

// A list that scrolls, with a thin scroll bar and something to say when it is empty.
ListView {
    id: list
    property string emptyText
    property string emptyExplanation

    clip: true
    boundsBehavior: Flickable.StopAtBounds
    topMargin: theme.smallSpacing
    bottomMargin: theme.smallSpacing
    reuseItems: true
    // No highlight gliding after the current row: it can keep the window drawing (see ChatPage).
    highlightFollowsCurrentItem: false
    QQC2.ScrollBar.vertical: ThemedScrollBar {}
    WheelScroll { view: list }

    Placeholder {
        anchors.centerIn: parent
        width: parent.width - theme.largeSpacing * 2
        visible: list.count === 0 && list.emptyText !== ""
        text: list.emptyText
        explanation: list.emptyExplanation
    }
}
