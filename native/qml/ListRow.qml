import QtQuick
import QtQuick.Controls as QQC2

// A row of a list that can be clicked: a hover tint, and the accent's tint when it is the open one.
// Its shades are of the surface it is on (palette.window: the window's background, or the sidebar's
// chrome), so a hovered or open row stands out the same on either.
QQC2.ItemDelegate {
    id: row
    width: ListView.view ? ListView.view.width : implicitWidth
    leftPadding: theme.spacing + theme.smallSpacing
    rightPadding: theme.spacing + theme.smallSpacing
    topPadding: theme.spacing
    bottomPadding: theme.spacing
    hoverEnabled: true
    // The row's color as drawn, the surface's own when idle: what is drawn around something on the row
    // (an avatar's ring) is in it.
    readonly property color fill: {
        theme.colors
        return row.highlighted ? theme.mix(row.palette.window, theme.accent, .16)
             : row.down ? theme.over(row.palette.window, .085)
             : row.hovered ? theme.over(row.palette.window, .06) : row.palette.window
    }
    background: Rectangle {
        x: theme.smallSpacing
        width: row.width - theme.smallSpacing * 2
        height: row.height
        radius: theme.radius
        color: row.highlighted || row.down || row.hovered ? row.fill : "transparent"
    }
}
