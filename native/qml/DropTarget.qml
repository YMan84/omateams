import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import Omawarp

// Files dragged over a chat: the place lights up, and the files dropped are handed on.
DropArea {
    id: area
    signal filesDropped(var urls)
    keys: ["text/uri-list"]
    onDropped: drop => {
        if (!drop.hasUrls) return
        area.filesDropped(drop.urls)
        drop.accept(Qt.CopyAction)
    }
    Rectangle {
        anchors.fill: parent
        anchors.margins: theme.spacing
        visible: area.containsDrag
        color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.12)
        border.color: theme.accent
        border.width: 2
        radius: theme.radius
        Placeholder {
            anchors.centerIn: parent
            width: parent.width - theme.largeSpacing * 4
            glyph: "attach"
            text: qsTr("Drop to attach")
        }
    }
}
