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
        // The same thin line focused or not: an accent frame around the message box looked loud.
        border.color: theme.line
    }
}
