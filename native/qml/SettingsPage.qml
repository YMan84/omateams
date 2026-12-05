import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import Omawarp

// The microphone, speakers and camera of the calls (the first entry of each list is the system
// default; the choice is used when a call starts), the scroll speed, how availability shows on
// avatars and whether my picture is beside my messages. Every choice is kept in the settings.
GridLayout {
    id: page
    objectName: "settingsPage"
    columns: 2
    columnSpacing: theme.largeSpacing
    rowSpacing: theme.spacing

    component DeviceCombo: ThemedCombo {
        id: combo
        required property string kind
        objectName: kind + "Combo"
        textRole: "name"
        valueRole: "id"
        Layout.fillWidth: true
        Layout.preferredWidth: theme.textSize * 24
        function refresh() {
            model = backend.mediaDevices(kind)
            const i = indexOfValue(backend.selectedDevice(kind))
            currentIndex = i >= 0 ? i : 0   // a chosen device that is unplugged shows the default
        }
        Component.onCompleted: refresh()
        onActivated: backend.selectDevice(kind, currentValue)
    }

    QQC2.Label { text: qsTr("Microphone:"); Layout.alignment: Qt.AlignRight }
    DeviceCombo { kind: "audioInput" }
    QQC2.Label { text: qsTr("Speakers:"); Layout.alignment: Qt.AlignRight }
    DeviceCombo { kind: "audioOutput" }
    QQC2.Label { text: qsTr("Camera:"); Layout.alignment: Qt.AlignRight }
    DeviceCombo { kind: "camera" }
    Item { width: 1; height: 1 }
    QQC2.Label {
        Layout.fillWidth: true
        Layout.preferredWidth: theme.textSize * 24
        wrapMode: Text.Wrap
        font.pixelSize: theme.smallTextSize
        color: theme.dim
        text: qsTr("The choice applies from the next call (the camera, the next time it is turned on).")
    }
    QQC2.Label { text: qsTr("Scroll speed:"); Layout.alignment: Qt.AlignRight }
    ThemedCombo {
        // Times what the touchpad or the mouse wheel sends; Qt Quick's own is about a quarter of
        // what the rest of the desktop does.
        objectName: "scrollSpeedCombo"
        Layout.fillWidth: true
        readonly property var speeds: [1, 2, 3, 4, 5, 6, 8, 10]
        model: speeds.map(s => "× " + s)
        currentIndex: Math.max(0, speeds.indexOf(preferences.scrollSpeed))
        onActivated: index => preferences.scrollSpeed = speeds[index]
    }
    QQC2.Label { text: qsTr("Availability:"); Layout.alignment: Qt.AlignRight }
    ThemedCombo {
        // Around every avatar, or Teams' dot in its corner.
        objectName: "presenceStyleCombo"
        Layout.fillWidth: true
        readonly property var styles: ["dot", "ring"]
        model: [qsTr("Dot in the corner"), qsTr("Ring around the picture")]
        currentIndex: Math.max(0, styles.indexOf(preferences.presenceStyle))
        onActivated: index => preferences.presenceStyle = styles[index]
    }
    QQC2.Label { text: qsTr("My picture:"); Layout.alignment: Qt.AlignRight }
    ThemedCombo {
        // Beside my own messages, at their right; hidden, my bubbles take its place.
        objectName: "ownAvatarCombo"
        Layout.fillWidth: true
        model: [qsTr("Shown beside my messages"), qsTr("Hidden")]
        currentIndex: preferences.showOwnAvatar ? 0 : 1
        onActivated: index => preferences.showOwnAvatar = index === 0
    }
}
