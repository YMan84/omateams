import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Effects
import QtQuick.Shapes
import "Icons.js" as Icons
import Omawarp

// A profile picture, cut round, with the availability as a ring around it in the availability's
// color (or, with presenceStyle "dot", as Teams' dot in the corner). Without a
// picture (or for group chats, which have no `mri`) the initials on a color worked out from the name.
Item {
    id: root
    property string name
    property string mri          // empty: no picture, no presence (group chats)
    property color ring: palette.window   // around the dot: the color behind the avatar (the surface it is on)
    // The dot's size as a part of the avatar's, and how far it hangs past the avatar's edge. As
    // Teams' (measured): the color about 31% of the avatar, in a thin edge of the color behind it
    // (4.5% of the avatar each side), flush in the corner. A fixed 2 px edge took half of a 30% dot
    // on a 2x screen.
    property real dotRatio: 0.4
    property real dotOverhang: 0
    // "dot" (the default, as in Teams) or "ring", as chosen in Settings (preferences.presenceStyle). A ring keeps the picture
    // inset by its width and a small gap even when there is no availability to show, so every avatar
    // of a list is the same size; with the dot the picture fills the avatar.
    property string presenceStyle: preferences.presenceStyle
    readonly property bool ringStyle: presenceStyle === "ring"
    readonly property real ringWidth: Math.max(1.5, root.width * 0.056) // 3/4 of the first try (0.075)
    readonly property real inset: ringStyle ? ringWidth + Math.max(1.5, root.width * 0.05) : 0
    readonly property bool hasPresence: root.presence !== "" && root.presence !== "PresenceUnknown"

    readonly property string presence: { backend.presenceRevision; return mri ? backend.presenceOf(mri) : "" }
    readonly property string picture: { backend.avatarRevision; return mri ? backend.avatarUrl(mri) : "" }

    implicitWidth: theme.avatarSize
    implicitHeight: theme.avatarSize

    Rectangle {
        objectName: "initials"
        anchors.fill: parent
        anchors.margins: root.inset
        radius: width / 2
        visible: image.status !== Image.Ready
        color: { theme.colors; return theme.person(root.name) }
        QQC2.Label {
            anchors.centerIn: parent
            text: Icons.initials(root.name)
            color: theme.light ? "white" : theme.background
            font.pixelSize: Math.max(8, (root.height - root.inset * 2) * 0.38)
            font.bold: true
        }
    }

    Image {
        id: image
        anchors.fill: parent
        anchors.margins: root.inset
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
        anchors.margins: root.inset
        visible: false
        layer.enabled: true
        Rectangle { anchors.fill: parent; radius: width / 2; color: "black" }
    }
    MultiEffect {
        anchors.fill: parent
        anchors.margins: root.inset
        visible: image.status === Image.Ready
        source: image
        maskEnabled: true
        maskSource: mask
        maskThresholdMin: 0.5
        maskSpreadAtMin: 1.0
    }

    Rectangle {
        objectName: "presenceRing"
        visible: root.ringStyle && root.hasPresence
        anchors.fill: parent
        radius: width / 2
        color: "transparent"
        border.width: root.ringWidth
        border.color: { theme.colors; return theme.presenceColor(root.presence) }
    }

    // Teams' dot: the color with its symbol inside (a check when available, a clock when away, a bar
    // for do not disturb, nothing when busy), an outline with an x when offline (an arrow when out of
    // office), in an edge of the color behind the avatar. Drawn once, like the rest: nothing moves.
    Rectangle {
        id: dot
        objectName: "presenceDot"
        visible: !root.ringStyle && root.hasPresence
        width: Math.max(8, Math.round(root.width * root.dotRatio))
        readonly property real edge: Math.max(1, root.width * 0.045)
        readonly property color tint: { theme.colors; return theme.presenceColor(root.presence) }
        readonly property bool outlined: theme.presenceOutlined(root.presence)
        height: width
        radius: width / 2
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.rightMargin: -root.dotOverhang
        anchors.bottomMargin: -root.dotOverhang
        color: root.ring
        Rectangle {
            objectName: "presenceDotColor"
            anchors.fill: parent
            anchors.margins: dot.edge
            radius: width / 2
            color: dot.outlined ? root.ring : dot.tint
            border.width: dot.outlined ? Math.max(1, width * 0.12) : 0
            border.color: dot.tint
            // Drawn as strokes, laid out around the dot's middle: a font's icons sit off the middle of
            // their box (the check came out to one side), and Qt reports the box, not the shape.
            Shape {
                id: symbol
                objectName: "presenceSymbol"
                readonly property string name: dot.visible ? theme.presenceSymbol(root.presence) : ""
                readonly property var lines: Icons.presenceStrokes(name)
                anchors.fill: parent
                visible: lines.length > 0
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    // On the color as the initials are on theirs; on an outline, in the outline's color.
                    strokeColor: dot.outlined ? dot.tint : (theme.light ? "white" : theme.background)
                    strokeWidth: Math.max(1, symbol.width * 0.13)
                    fillColor: "transparent"
                    capStyle: ShapePath.RoundCap
                    joinStyle: ShapePath.RoundJoin
                    PathMultiline {
                        paths: symbol.lines.map(line => line.map(p => Qt.point(p[0] * symbol.width, p[1] * symbol.height)))
                    }
                }
            }
        }
    }
}
