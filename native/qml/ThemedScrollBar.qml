import QtQuick
import QtQuick.Controls as QQC2

// A thin scroll bar in the theme's colors that shows while scrolling or under the mouse.
QQC2.ScrollBar {
    id: bar
    padding: 2
    contentItem: Rectangle {
        implicitWidth: bar.hovered || bar.pressed ? 8 : 5
        implicitHeight: implicitWidth
        radius: width / 2
        color: bar.pressed ? theme.dim : theme.faint
        opacity: bar.policy === QQC2.ScrollBar.AlwaysOn || (bar.active && bar.size < 1.0) ? 0.8 : 0
        Behavior on opacity { NumberAnimation { duration: 200 } }
    }
}
