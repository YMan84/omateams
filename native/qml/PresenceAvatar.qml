import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Effects
import "Icons.js" as Icons

// A profile picture, cut round, with the availability dot, as in Teams. Without a picture (or for
// group chats, which have no `mri`) the initials on a color worked out from the name.
Item {
    id: root
    property string name
    property string mri          // empty: no picture, no presence (group chats)
    property color ring: theme.background   // around the dot: the color behind the avatar
    // The dot's size as a part of the avatar's, and how far it hangs past the avatar's edge
    // (the sidebar's lists show a bigger one, easier to see at a glance).
    property real dotRatio: 0.3
    property real dotOverhang: 0

    readonly property string presence: { backend.presenceRevision; return mri ? backend.presenceOf(mri) : "" }
    readonly property string picture: { backend.avatarRevision; return mri ? backend.avatarUrl(mri) : "" }

    implicitWidth: theme.avatarSize
    implicitHeight: theme.avatarSize

    Rectangle {
        objectName: "initials"
        anchors.fill: parent
        radius: width / 2
        visible: image.status !== Image.Ready
        color: { theme.colors; return theme.person(root.name) }
        QQC2.Label {
            anchors.centerIn: parent
            text: Icons.initials(root.name)
            color: theme.light ? "white" : theme.background
            font.pixelSize: Math.max(8, root.height * 0.38)
            font.bold: true
        }
    }

    Image {
        id: image
        anchors.fill: parent
        source: root.picture
        visible: false
        asynchronous: true
        fillMode: Image.PreserveAspectCrop
        sourceSize.width: Math.ceil(root.width * 2)
        sourceSize.height: Math.ceil(root.height * 2)
    }
    Item {
        id: mask
        anchors.fill: parent
        visible: false
        layer.enabled: true
        Rectangle { anchors.fill: parent; radius: width / 2; color: "black" }
    }
    MultiEffect {
        anchors.fill: parent
        visible: image.status === Image.Ready
        source: image
        maskEnabled: true
        maskSource: mask
        maskThresholdMin: 0.5
        maskSpreadAtMin: 1.0
    }

    Rectangle {
        objectName: "presenceDot"
        visible: root.presence !== "" && root.presence !== "PresenceUnknown"
        width: Math.max(8, Math.round(root.width * root.dotRatio))
        height: width
        radius: width / 2
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.rightMargin: -root.dotOverhang
        anchors.bottomMargin: -root.dotOverhang
        color: { theme.colors; return theme.presenceColor(root.presence) }
        border.width: 2
        border.color: root.ring
    }
}
