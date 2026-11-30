import QtQuick
import QtQuick.Controls as QQC2

// A line between groups of a PopupMenu; a hidden one takes no room.
QQC2.MenuSeparator {
    height: visible ? implicitHeight : 0
    topPadding: theme.smallSpacing
    bottomPadding: theme.smallSpacing
    contentItem: Rectangle { implicitHeight: 1; color: theme.line }
}
