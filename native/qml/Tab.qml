import QtQuick
import QtQuick.Controls as QQC2

// A tab of a TabBar: an icon over a short name, the accent and a line under it when it is chosen,
// and a count of unread things.
QQC2.TabButton {
    id: tab
    property string glyph
    property int count: 0
    hoverEnabled: true
    padding: theme.smallSpacing
    implicitHeight: theme.controlHeight * 1.5
    Accessible.name: text

    contentItem: Column {
        spacing: 1
        Item {
            width: parent.width
            height: icon.implicitHeight
            Glyph {
                id: icon
                anchors.horizontalCenter: parent.horizontalCenter
                name: tab.glyph
                color: tab.checked ? theme.accent : theme.dim
            }
            Rectangle {
                visible: tab.count > 0
                anchors.left: icon.right
                anchors.leftMargin: -theme.smallSpacing
                anchors.top: icon.top
                anchors.topMargin: -theme.smallSpacing
                height: theme.smallTextSize + 4
                width: Math.max(height, countLabel.implicitWidth + 6)
                radius: height / 2
                color: theme.accent
                QQC2.Label {
                    id: countLabel
                    anchors.centerIn: parent
                    text: tab.count > 99 ? "99+" : tab.count
                    color: theme.accentForeground
                    font.pixelSize: theme.smallTextSize - 1
                    font.bold: true
                }
            }
        }
        QQC2.Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: tab.text
            color: tab.checked ? theme.accent : theme.dim
            font.pixelSize: theme.smallTextSize
            elide: Text.ElideRight
        }
    }
    background: Rectangle {
        color: { theme.colors; return tab.hovered && !tab.checked ? theme.over(tab.palette.window, .06) : "transparent" } // of the surface it is on
        radius: theme.radius
        Rectangle {
            visible: tab.checked
            anchors.bottom: parent.bottom
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.width * 0.6
            height: 2
            radius: 1
            color: theme.accent
        }
    }
}
