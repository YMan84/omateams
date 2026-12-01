import QtQuick
import QtQuick.Controls as QQC2

// One emoji of the picker (EmojiPicker.qml): its name on hover, a frame when the keyboard is on it.
QQC2.AbstractButton {
    id: cell
    property string emoji
    property string tip
    property bool big: false
    property bool current: false

    hoverEnabled: true
    contentItem: QQC2.Label {
        text: cell.emoji
        font.pixelSize: Math.round(theme.textSize * (cell.big ? 1.6 : 1.4))
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
    background: Rectangle {
        radius: theme.radius
        color: cell.hovered || cell.current ? theme.hover : "transparent"
        border.width: cell.current ? 1 : 0
        border.color: theme.accent
    }
    QQC2.ToolTip.text: cell.tip
    QQC2.ToolTip.visible: hovered && cell.tip !== ""
    QQC2.ToolTip.delay: 600
}
