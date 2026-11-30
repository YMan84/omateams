import QtQuick
import "Icons.js" as Icons

// An icon from Icons.js, drawn in a theme color at the icon size (or `size`).
Text {
    property string name
    property real size: theme.iconSize
    text: Icons.glyph(name)
    font.family: theme.font
    font.pixelSize: size
    color: theme.text
    horizontalAlignment: Text.AlignHCenter
    verticalAlignment: Text.AlignVCenter
    Accessible.ignored: true
}
