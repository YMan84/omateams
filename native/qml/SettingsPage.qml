import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import Omawarp

// The microphone, speakers and camera of the calls (the first entry of each list is the system
// default; the choice is used when a call starts), the scroll speed, how availability shows on
// avatars, whether my picture is beside my messages, and the notifications' sound. Every choice is
// kept in the settings; the scroll speed and the sound in omawarp's (Scrolling, NotificationSound).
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
        // A fine-tune on top of the browsers' scrolling (omawarp's Scrolling, its
        // decisions/touchpad-scrolling.md): × 1 scrolls as Chromium and Firefox do under the same
        // Hyprland scroll_factor. "Scroll faster" and "Scroll slower" in the command palette change it
        // too: a speed between these shows as itself.
        objectName: "scrollSpeedCombo"
        Layout.fillWidth: true
        readonly property var presets: [0.5, 0.75, 1, 1.25, 1.5, 2, 3]
        readonly property var speeds: presets.indexOf(Scrolling.speed) >= 0 ? presets
                                                                             : presets.concat([Scrolling.speed]).sort((a, b) => a - b)
        model: speeds.map(s => s === 1 ? qsTr("× 1, as the browsers") : "× " + s)
        currentIndex: Math.max(0, speeds.indexOf(Scrolling.speed))
        onActivated: index => Scrolling.speed = speeds[index]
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
    // Level with the choice when the buttons went under it.
    QQC2.Label { text: qsTr("Sound:"); Layout.alignment: Qt.AlignRight | (sound.narrow ? Qt.AlignTop : Qt.AlignVCenter) }
    // One sound for every notification (omawarp's decisions/notification-sound.md): the desktop
    // theme's message sound, a file of my own, or none. The grid labels the row, so without its own
    // title; where the row is narrow, its buttons go under the choice.
    SoundSetting { id: sound; objectName: "soundSetting"; Layout.fillWidth: true; defaultName: "message-new-instant"; showTitle: false }
}
