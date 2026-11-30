import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts

// The microphone, speakers and camera of the calls. The first entry of each list is the system
// default; the choice is kept in the settings and used when a call starts.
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
}
