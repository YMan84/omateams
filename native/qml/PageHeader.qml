import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts

// The bar at the top of a page: an optional back button, the title, and the page's buttons
// (children placed at the right), with a line under it.
Item {
    id: header
    property string title
    property string subtitle
    property bool showBack: false
    default property alias buttons: actions.data
    signal back()

    Layout.fillWidth: true
    implicitHeight: theme.controlHeight + theme.spacing * 2 + 1

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: header.showBack ? theme.smallSpacing : theme.largeSpacing
        anchors.rightMargin: theme.smallSpacing
        anchors.bottomMargin: 1
        spacing: theme.smallSpacing
        IconButton {
            visible: header.showBack
            glyph: "back"
            tip: qsTr("Back")
            onClicked: header.back()
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            QQC2.Label {
                Layout.fillWidth: true
                text: header.title
                font.bold: true
                font.pixelSize: theme.largeTextSize
                elide: Text.ElideRight
            }
            QQC2.Label {
                Layout.fillWidth: true
                visible: text !== ""
                text: header.subtitle
                color: theme.dim
                font.pixelSize: theme.smallTextSize
                elide: Text.ElideRight
            }
        }
        RowLayout {
            id: actions
            spacing: 0
        }
    }
    Divider { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom }
}
