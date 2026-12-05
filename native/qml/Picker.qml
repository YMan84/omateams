import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts

// One list to type into, for the command palette (Ctrl+P) and "Go to chat" (Ctrl+G). It works as
// omawarp's Picker does in OmaBraids and omaci: typing narrows it to the items holding every word typed
// (in the name or the detail), Up and Down move, Enter picks, Esc closes, a click picks. Drawn in
// OmaTeams' own look: a card near the top of the window. Items are {name, detail, key, glyph}; `show`
// takes a function that gets the item chosen, called once the card has closed.
QQC2.Popup {
    id: picker
    objectName: "picker"
    property string heading: ""
    property var items: []
    property var then: null
    property int current: 0
    readonly property var shown: filter(items, field.text)

    function filter(list, text) {
        const words = text.toLowerCase().split(/\s+/).filter(w => w !== "")
        return list.filter(item => {
            const haystack = (item.name + " " + (item.detail || "")).toLowerCase()
            return words.every(w => haystack.includes(w))
        })
    }
    function show(title, list, pick) {
        heading = title
        items = list
        then = pick
        field.text = ""
        current = 0
        open()
        field.forceActiveFocus()
    }
    function choose(i) {
        const item = shown[i]
        if (!item) return
        const pick = then
        close()
        if (pick) pick(item)
    }
    function move(by) {
        if (shown.length === 0) return
        current = Math.max(0, Math.min(shown.length - 1, current + by))
        list.positionViewAtIndex(current, ListView.Contain)
    }

    parent: QQC2.Overlay.overlay
    modal: true
    dim: true
    x: Math.round((parent.width - width) / 2)
    y: Math.round(parent.height * 0.12)
    width: Math.min(theme.textSize * 46, parent.width - theme.largeSpacing * 2)
    padding: theme.spacing
    // The rows' hover and open shades are of the card (ListRow takes them from palette.window).
    palette.window: theme.panel
    background: Rectangle {
        color: theme.panel
        border.color: theme.line
        radius: theme.radius
    }
    onOpened: field.forceActiveFocus()

    contentItem: ColumnLayout {
        spacing: theme.smallSpacing
        InputField {
            id: field
            objectName: "pickerField"
            Layout.fillWidth: true
            glyph: "search"
            placeholderText: picker.heading
            onTextChanged: { picker.current = 0; list.positionViewAtBeginning() }
            Keys.onUpPressed: picker.move(-1)
            Keys.onDownPressed: picker.move(1)
            Keys.onPressed: event => {
                if (event.key === Qt.Key_PageUp) { picker.move(-8); event.accepted = true }
                else if (event.key === Qt.Key_PageDown) { picker.move(8); event.accepted = true }
            }
            Keys.onReturnPressed: picker.choose(picker.current)
            Keys.onEnterPressed: picker.choose(picker.current)
            Keys.onEscapePressed: picker.close()
        }
        ListView {
            id: list
            objectName: "pickerList"
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(contentHeight, picker.parent ? picker.parent.height * 0.55 : contentHeight)
            visible: count > 0
            clip: true
            model: picker.shown
            highlightFollowsCurrentItem: false
            boundsBehavior: Flickable.StopAtBounds
            QQC2.ScrollBar.vertical: ThemedScrollBar {}
            WheelScroll { view: list }
            delegate: ListRow {
                id: row
                required property var modelData
                required property int index
                highlighted: index === picker.current
                onClicked: picker.choose(index)
                contentItem: RowLayout {
                    spacing: theme.spacing
                    Glyph {
                        Layout.preferredWidth: theme.iconSize * 1.3
                        name: row.modelData.glyph || ""
                        color: theme.dim
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: row.modelData.name
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                    }
                    QQC2.Label {
                        visible: text !== ""
                        text: row.modelData.detail || ""
                        textFormat: Text.PlainText
                        font.pixelSize: theme.smallTextSize
                        color: theme.dim
                    }
                    QQC2.Label {
                        visible: text !== ""
                        text: row.modelData.key || ""
                        textFormat: Text.PlainText
                        font.pixelSize: theme.smallTextSize
                        color: theme.faint
                    }
                }
            }
        }
        QQC2.Label {
            objectName: "pickerEmpty"
            visible: picker.shown.length === 0
            Layout.fillWidth: true
            Layout.margins: theme.spacing
            text: qsTr("Nothing matches")
            color: theme.dim
        }
    }
}
