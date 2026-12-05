import QtQuick
import QtQuick.Controls as QQC2
import Omawarp

// One emoji of the picker (EmojiPicker.qml): its name on hover, a frame when the keyboard is on it.
// An organization's own emoji is its picture, a still one (the picker draws nothing while open and
// idle), with its :name: until the picture is downloaded.
QQC2.AbstractButton {
    id: cell
    property string emoji
    property string key
    property bool custom: false
    readonly property string picture: { backend.mediaRevision; return cell.custom ? backend.reactionPicture(cell.key, false) : "" }
    property string tip
    property bool big: false
    property bool current: false

    hoverEnabled: true
    contentItem: Item {
        QQC2.Label {
            anchors.fill: parent
            visible: cell.picture === ""
            text: cell.emoji
            font.pixelSize: cell.custom ? theme.smallTextSize : Math.round(theme.textSize * (cell.big ? 1.6 : 1.4))
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        Image {
            objectName: "customEmojiPicture"
            anchors.centerIn: parent
            visible: cell.picture !== ""
            width: Math.round(theme.textSize * (cell.big ? 1.6 : 1.4))
            height: width
            source: cell.picture
            sourceSize.width: width * 2
            sourceSize.height: height * 2
            fillMode: Image.PreserveAspectFit
            asynchronous: true
        }
    }
    background: Rectangle {
        radius: theme.radius
        color: cell.hovered || cell.current ? theme.hover : "transparent"
        border.width: cell.current ? 1 : 0
        border.color: theme.accent
    }
    QQC2.ToolTip.text: cell.tip
    QQC2.ToolTip.visible: hovered && cell.tip !== ""
    QQC2.ToolTip.delay: 600
}
