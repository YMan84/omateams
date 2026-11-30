import QtQuick

// A thin line between two parts of the window; `vertical` stands it up.
Rectangle {
    property bool vertical: false
    implicitWidth: vertical ? 1 : 0
    implicitHeight: vertical ? 0 : 1
    color: theme.line
}
