import QtQuick
import QtQuick.Controls as QQC2

// A drop-down list in the theme's colors.
QQC2.ComboBox {
    id: combo
    implicitHeight: theme.controlHeight
    leftPadding: theme.spacing + 2
    rightPadding: theme.controlHeight
    hoverEnabled: true

    contentItem: QQC2.Label {
        text: combo.displayText
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    indicator: Glyph {
        x: combo.width - width - theme.spacing - 2
        anchors.verticalCenter: parent.verticalCenter
        name: "chevron-down"
        size: theme.smallTextSize
        color: theme.dim
    }
    background: Rectangle {
        radius: theme.radius
        color: combo.hovered ? theme.hover : theme.panel
        border.width: 1
        border.color: combo.activeFocus || combo.popup.visible ? theme.accent : theme.line
    }
    delegate: QQC2.ItemDelegate {
        id: entry
        required property var model
        required property int index
        width: ListView.view ? ListView.view.width : implicitWidth
        implicitHeight: theme.controlHeight
        highlighted: combo.highlightedIndex === index
        contentItem: QQC2.Label {
            // An array of words, an array of objects, or a model with roles.
            text: {
                const data = entry.model.modelData !== undefined ? entry.model.modelData : entry.model
                return combo.textRole && typeof data === "object" ? data[combo.textRole] : data
            }
            color: combo.currentIndex === entry.index ? theme.accent : theme.text
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        background: Rectangle { radius: theme.radius; color: entry.highlighted ? theme.hover : "transparent" }
    }
    popup: QQC2.Popup {
        y: combo.height + 2
        width: combo.width
        implicitHeight: Math.min(contentItem.implicitHeight + topPadding + bottomPadding, theme.textSize * 24)
        padding: theme.smallSpacing
        contentItem: ListView {
            id: choices
            clip: true
            implicitHeight: contentHeight
            model: combo.popup.visible ? combo.delegateModel : null
            currentIndex: combo.highlightedIndex
            QQC2.ScrollBar.vertical: ThemedScrollBar {}
            WheelScroll { view: choices }
        }
        background: Rectangle { color: theme.panel; border.color: theme.line; radius: theme.radius }
    }
}
