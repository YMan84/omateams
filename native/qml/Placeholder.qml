import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts

// What an empty place says: an icon, a line, a quieter explanation, and an optional button.
ColumnLayout {
    id: placeholder
    property string glyph
    property string text
    property string explanation
    property string actionText
    property string actionGlyph
    signal action()

    spacing: theme.spacing
    Glyph {
        Layout.alignment: Qt.AlignHCenter
        visible: placeholder.glyph !== ""
        name: placeholder.glyph
        size: theme.iconSize * 2.5
        color: theme.faint
    }
    QQC2.Label {
        Layout.fillWidth: true
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        text: placeholder.text
        font.pixelSize: theme.largeTextSize
        color: theme.dim
    }
    QQC2.Label {
        Layout.fillWidth: true
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        visible: text !== ""
        text: placeholder.explanation
        color: theme.faint
    }
    TextButton {
        Layout.alignment: Qt.AlignHCenter
        Layout.topMargin: theme.spacing
        visible: placeholder.actionText !== ""
        text: placeholder.actionText
        glyph: placeholder.actionGlyph
        primary: true
        onClicked: placeholder.action()
    }
}
