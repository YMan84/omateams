import QtQuick
import QtQuick.Controls as QQC2

// A menu in the theme's colors: MenuEntry items, MenuLine between groups.
QQC2.Menu {
    id: menu
    padding: theme.smallSpacing
    implicitWidth: Math.max(theme.textSize * 14, contentItem.implicitWidth + leftPadding + rightPadding)
    background: Rectangle {
        color: theme.panel
        border.color: theme.line
        radius: theme.radius
    }
}
