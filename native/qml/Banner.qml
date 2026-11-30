import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts

// A message inside the page: information, a warning or an error, with an optional action and an
// optional cross to close it.
Rectangle {
    id: banner
    property string kind: "info"     // "info", "warning", "error"
    property string text
    property int textFormat: Text.PlainText
    property string actionText
    property string actionGlyph
    property bool closable: false
    signal action()
    signal closed()

    readonly property color tone: kind === "error" ? theme.bad : (kind === "warning" ? theme.warn : theme.accent)
    implicitHeight: row.implicitHeight + theme.spacing * 2
    radius: theme.radius
    color: kind === "error" ? theme.badSoft : (kind === "warning" ? theme.warnSoft : theme.accentSoft)
    border.width: 1
    border.color: Qt.rgba(tone.r, tone.g, tone.b, 0.5)

    RowLayout {
        id: row
        anchors.fill: parent
        anchors.leftMargin: theme.spacing + 2
        anchors.rightMargin: theme.smallSpacing
        anchors.topMargin: theme.spacing
        anchors.bottomMargin: theme.spacing
        spacing: theme.spacing
        Glyph {
            name: banner.kind === "error" ? "error" : (banner.kind === "warning" ? "warning" : "info")
            color: banner.tone
            size: theme.textSize
        }
        QQC2.Label {
            Layout.fillWidth: true
            text: banner.text
            textFormat: banner.textFormat
            wrapMode: Text.Wrap
            maximumLineCount: 4
            elide: Text.ElideRight
        }
        TextButton {
            visible: banner.actionText !== ""
            text: banner.actionText
            glyph: banner.actionGlyph
            flat: true
            onClicked: banner.action()
        }
        IconButton {
            visible: banner.closable
            glyph: "close"
            glyphSize: theme.smallTextSize
            tint: theme.dim
            onClicked: banner.closed()
        }
    }
}
