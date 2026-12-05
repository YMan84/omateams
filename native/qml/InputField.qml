import QtQuick
import QtQuick.Controls as QQC2

// A one-line text field. With `glyph` an icon sits at its start (a search field); with `clearable`
// a small cross empties it.
QQC2.TextField {
    id: field
    property string glyph
    property bool clearable: false

    implicitHeight: theme.controlHeight
    leftPadding: glyph !== "" ? theme.controlHeight + theme.smallSpacing : theme.spacing + 2
    rightPadding: clear.visible ? clear.width + theme.smallSpacing : theme.spacing + 2
    color: theme.text
    placeholderTextColor: theme.faint
    selectionColor: theme.selection
    selectedTextColor: theme.text
    verticalAlignment: TextInput.AlignVCenter

    background: Rectangle {
        radius: theme.radius
        color: { theme.colors; return theme.over(field.palette.window, .035) } // the panel shade of the surface it is on
        border.width: 1
        // Focused, as the message box (TextBox): three quarters of the way to the accent.
        border.color: field.activeFocus ? theme.mix(theme.line, theme.accent, 0.75) : theme.line
        Glyph {
            visible: field.glyph !== ""
            name: field.glyph
            size: theme.textSize
            color: theme.faint
            width: theme.controlHeight
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    IconButton {
        id: clear
        visible: field.clearable && field.text.length > 0
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        height: parent.height
        width: height
        glyph: "close"
        glyphSize: theme.smallTextSize
        tint: theme.dim
        onClicked: { field.clear(); field.forceActiveFocus() }
    }
}
