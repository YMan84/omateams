import QtQuick
import QtQuick.Controls as QQC2

// Something is under way: a braille character turning, in the accent.
QQC2.Label {
    id: spinner
    property bool running: true
    property int frame: 0
    readonly property var frames: ["⠋", "⠙", "⠹", "⠸", "⠼", "⠴", "⠦", "⠧", "⠇", "⠏"]

    visible: running
    text: frames[frame % frames.length]
    color: theme.accent
    font.pixelSize: theme.iconSize
    Accessible.ignored: true

    Timer {
        interval: 90
        repeat: true
        running: spinner.running && spinner.visible
        onTriggered: spinner.frame = (spinner.frame + 1) % spinner.frames.length
    }
}
