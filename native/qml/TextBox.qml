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
        border.color: area.activeFocus ? theme.accent : theme.line
    }
}
