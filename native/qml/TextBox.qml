import QtQuick
import QtQuick.Controls as QQC2

// A text field of several lines that wraps, framed like InputField.
QQC2.TextArea {
    id: area
    color: theme.text
    placeholderTextColor: theme.faint
    selectionColor: theme.selection
    selectedTextColor: theme.text
    wrapMode: TextEdit.Wrap
    padding: theme.spacing
    leftPadding: theme.spacing + 2
    rightPadding: theme.spacing + 2
    background: Rectangle {
        implicitHeight: theme.controlHeight
        radius: theme.radius
        color: theme.panel
        border.width: 1
        // Focused, the thin line is three quarters of the way to the accent: the full accent looked loud.
        border.color: area.activeFocus ? theme.mix(theme.line, theme.accent, 0.75) : theme.line
    }
}
