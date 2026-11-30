import QtQuick
import QtQuick.Controls as QQC2

// The heading of a group in a list (a team above its channels, a day above its meetings).
QQC2.Label {
    required property string section
    width: ListView.view ? ListView.view.width : implicitWidth
    leftPadding: theme.largeSpacing
    topPadding: theme.spacing + theme.smallSpacing
    bottomPadding: theme.smallSpacing
    text: section
    color: theme.dim
    font.bold: true
    font.pixelSize: theme.smallTextSize
    elide: Text.ElideRight
}
