import QtQuick
import QtQuick.Controls as QQC2

// A row of a list that can be clicked: a hover tint, and the accent's tint when it is the open one.
QQC2.ItemDelegate {
    id: row
    width: ListView.view ? ListView.view.width : implicitWidth
    leftPadding: theme.spacing + theme.smallSpacing
    rightPadding: theme.spacing + theme.smallSpacing
    topPadding: theme.spacing
    bottomPadding: theme.spacing
    hoverEnabled: true
    background: Rectangle {
        x: theme.smallSpacing
        width: row.width - theme.smallSpacing * 2
        height: row.height
        radius: theme.radius
        color: row.highlighted ? theme.accentSoft : (row.down ? theme.raised : (row.hovered ? theme.hover : "transparent"))
    }
}
