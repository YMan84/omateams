import QtQuick
import QtQuick.Controls as QQC2

// One entry of a PopupMenu: an icon, the words, and a check mark when it is checkable and checked.
// A hidden entry takes no room.
QQC2.MenuItem {
    id: entry
    property string glyph

    height: visible ? implicitHeight : 0
    implicitHeight: theme.controlHeight
    leftPadding: theme.spacing
    rightPadding: theme.spacing
    opacity: enabled ? 1 : 0.45

    indicator: Item {}
    arrow: Item {}
    contentItem: Row {
        spacing: theme.spacing
        Glyph {
            width: theme.iconSize * 1.3
            name: entry.checkable ? (entry.checked ? "check" : "") : entry.glyph
            size: theme.textSize
            color: entry.checked ? theme.accent : theme.dim
            anchors.verticalCenter: parent.verticalCenter
        }
        QQC2.Label {
            text: entry.text
            color: theme.text
            anchors.verticalCenter: parent.verticalCenter
        }
    }
    background: Rectangle {
        radius: theme.radius
        color: entry.highlighted ? theme.hover : "transparent"
    }
}
