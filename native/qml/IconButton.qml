import QtQuick
import QtQuick.Controls as QQC2

// A button that is only an icon, with its name as a tooltip. Checked ones are drawn in the accent.
QQC2.AbstractButton {
    id: button
    property string glyph
    property string tip
    property color tint: theme.text
    property real glyphSize: theme.iconSize

    implicitWidth: theme.controlHeight
    implicitHeight: theme.controlHeight
    hoverEnabled: true
    focusPolicy: Qt.NoFocus
    opacity: enabled ? 1 : 0.4
    Accessible.name: tip

    contentItem: Glyph {
        name: button.glyph
        size: button.glyphSize
        color: button.checked ? theme.accent : button.tint
    }
    background: Rectangle {
        radius: theme.radius
        color: button.down ? theme.raised : (button.hovered || button.checked ? theme.hover : "transparent")
    }

    QQC2.ToolTip.text: tip
    QQC2.ToolTip.visible: hovered && tip !== ""
    QQC2.ToolTip.delay: 600
}
