import QtQuick
import QtQuick.Controls as QQC2

// A button with words (and an optional icon). `primary` fills it with the accent; `flat` drops the
// frame; checked ones are framed and written in the accent.
QQC2.AbstractButton {
    id: button
    property string glyph
    property bool primary: false
    property bool flat: false
    property color tint: primary ? theme.accentForeground : (checked ? theme.accent : theme.text)

    implicitHeight: theme.controlHeight
    implicitWidth: Math.max(implicitHeight, row.implicitWidth + leftPadding + rightPadding)
    leftPadding: theme.largeSpacing
    rightPadding: theme.largeSpacing
    hoverEnabled: true
    opacity: enabled ? 1 : 0.45
    Accessible.name: text

    contentItem: Item {
        implicitWidth: row.implicitWidth
        Row {
            id: row
            anchors.centerIn: parent
            spacing: theme.spacing
            Glyph {
                visible: button.glyph !== ""
                name: button.glyph
                size: theme.textSize
                color: button.tint
                anchors.verticalCenter: parent.verticalCenter
            }
            QQC2.Label {
                text: button.text
                color: button.tint
                font.bold: button.primary
                anchors.verticalCenter: parent.verticalCenter
            }
        }
    }
    background: Rectangle {
        radius: theme.radius
        color: button.primary ? (button.down ? Qt.darker(theme.accent, 1.15) : (button.hovered ? Qt.lighter(theme.accent, 1.08) : theme.accent))
             : (button.down ? theme.raised : (button.hovered ? theme.hover : (button.flat ? "transparent" : theme.panel)))
        border.width: button.primary || (button.flat && !button.checked) ? 0 : 1
        border.color: button.checked ? theme.accent : theme.line
    }
}
