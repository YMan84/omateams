import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts

// The emoji picker, one for the window (Main.qml: app.pickEmoji): for a reaction (the React
// button, the add-reaction chip) and for the message box's emoji button. It opens at the button
// that asked for it: `beside` it (reactions: always to its right, its row level with the button,
// so the mouse goes right from React to the emoji), or above it (the message box), below when
// there is no room. It opens as one small
// row: the quick reactions, learned from use (`emojis.quick`), and a narrow search, focused, so
// typing finds at once. Typing widens the picker to the matches' grid, which shows away from the
// button, the row staying where it opened (Enter takes the first match, the arrows move, Esc
// closes). Every pick counts toward the quick reactions. For a reaction (opened beside the React
// button) the organization's own emoji take part too, as pictures; the message box cannot send them yet.
QQC2.Popup {
    id: picker
    objectName: "emojiPicker"

    // Called with (key, emoji) for the emoji picked.
    property var onPick: null
    property bool towardStart: false
    property bool beside: false
    property int selected: 0 // in emojis' grid, for the keyboard
    property bool above: true // opened above its button: grows upward when the matches show
    readonly property bool searching: search.text.trim() !== ""
    // As many rows as the matches take (search rows have no headers), at most seven: set once the
    // grid has taken the new matches (resizing it in the middle of that upsets its rows).
    property int gridRows: 1
    Connections {
        target: emojis
        function onQueryChanged() { Qt.callLater(picker.fitGrid) }
    }
    function fitGrid() { picker.gridRows = Math.min(7, Math.max(1, Math.ceil(emojis.count / 8))) }

    readonly property real cell: Math.round(theme.controlHeight * 1.15)

    // Opens at `anchor` (an item); `callback(key, emoji)` gets the pick.
    function show(anchor, towardStart, callback, beside) {
        picker.onPick = callback
        picker.towardStart = towardStart
        picker.beside = beside === true
        emojis.withCustom = picker.beside
        picker.parent = anchor
        // The matches above the row when they fit there, else below it.
        const top = anchor.mapToItem(null, 0, 0).y
        picker.above = picker.beside ? top >= picker.cell * 7 + theme.spacing * 2
                                     : top >= picker.height + picker.cell * 7 + theme.spacing * 2
        picker.open()
    }
    function pick(entry) {
        if (!entry || !entry.key) return
        emojis.recordUse(entry.key)
        const callback = picker.onPick
        picker.close()
        if (callback) callback(entry.key, entry.emoji)
    }
    function move(by) {
        if (emojis.count === 0) return
        picker.selected = Math.max(0, Math.min(emojis.count - 1, picker.selected + by))
        const row = emojis.rowOf(picker.selected)
        if (row >= 0) grid.positionViewAtIndex(row, ListView.Contain)
    }

    // Kept inside the window, a little off its edges.
    margins: theme.spacing
    padding: theme.spacing
    modal: false
    focus: true
    closePolicy: QQC2.Popup.CloseOnEscape | QQC2.Popup.CloseOnPressOutsideParent
    // One row while nothing is typed; as wide as the matches' grid while searching. Toward the
    // start, the right edge stays at the button as it widens.
    readonly property real compactWidth: quickRow.implicitWidth + theme.smallSpacing + picker.searchWidth + picker.padding * 2
    // Narrow while nothing is typed (no magnifier: "Find" says it): just room for the word, with slim
    // padding; it fills the row once searching.
    readonly property real searchWidth: Math.ceil(findWord.advanceWidth) + (theme.smallSpacing + 2) * 2 + 2
    TextMetrics { id: findWord; font: search.font; text: search.placeholderText }
    readonly property real fullWidth: Math.max(picker.compactWidth, picker.cell * 8 + picker.padding * 2 + theme.spacing)
    width: picker.searching ? picker.fullWidth : picker.compactWidth
    x: picker.beside ? (parent ? parent.width + theme.smallSpacing : 0)
                     : (picker.towardStart && parent ? parent.width - width : 0)
    // Beside: the row's middle level with the button's, whichever way the matches grow.
    readonly property real rowMiddle: picker.above ? height - picker.padding - pickerRow.height / 2 : picker.padding + pickerRow.height / 2
    y: picker.beside ? (parent ? parent.height / 2 : 0) - picker.rowMiddle
                     : (picker.above ? -height - theme.smallSpacing : (parent ? parent.height + theme.smallSpacing : 0))
    onOpened: {
        search.text = ""
        emojis.query = ""
        picker.selected = 0
        grid.positionViewAtBeginning()
        search.forceActiveFocus()
    }
    onClosed: {
        emojis.query = ""
        emojis.withCustom = false
        picker.parent = picker.home
    }
    property Item home: null
    Component.onCompleted: picker.home = picker.parent

    background: Rectangle { color: theme.panel; border.color: theme.line; radius: theme.radius }

    // The row (quick reactions, then the search) stays at the button: above it the matches show on
    // top of it, below it under it.
    contentItem: GridLayout {
        columns: 1
        rowSpacing: theme.smallSpacing

        RowLayout {
            id: pickerRow
            Layout.row: picker.above ? 1 : 0
            Layout.fillWidth: true
            spacing: theme.smallSpacing

            // The quick reactions: the most used, first.
            Row {
                id: quickRow
                objectName: "emojiQuick"
                Layout.alignment: Qt.AlignVCenter
                spacing: theme.smallSpacing
                Repeater {
                    model: emojis.quick
                    delegate: EmojiCell {
                        required property var modelData
                        width: Math.round(picker.cell * 1.15)
                        height: width
                        emoji: modelData.emoji
                        key: modelData.key
                        custom: modelData.custom === true
                        tip: modelData.name
                        big: true
                        onClicked: picker.pick(modelData)
                    }
                }
            }

            InputField {
                id: search
                objectName: "emojiSearch"
                Layout.fillWidth: true
                Layout.minimumWidth: picker.searchWidth
                Layout.alignment: Qt.AlignVCenter
                placeholderText: qsTr("Find")
                leftPadding: theme.smallSpacing + 2
                rightPadding: theme.smallSpacing + 2
                onTextChanged: {
                    emojis.query = text
                    picker.selected = 0
                    grid.positionViewAtBeginning()
                }
                Keys.onPressed: event => {
                    switch (event.key) {
                    case Qt.Key_Return:
                    case Qt.Key_Enter:
                        picker.pick(emojis.at(picker.selected))
                        break
                    case Qt.Key_Down: picker.move(8); break
                    case Qt.Key_Up: picker.move(-8); break
                    case Qt.Key_Right: if (search.cursorPosition === search.length) picker.move(1); else return; break
                    case Qt.Key_Left: if (search.cursorPosition === search.length && picker.selected > 0) picker.move(-1); else return; break
                    default: return
                    }
                    event.accepted = true
                }
                Keys.onEscapePressed: picker.close()
            }
        }

        // Only while searching: opened, the picker is the one row. The frame
        // takes as many rows as the matches; the list in it keeps one height (resizing a list
        // while it takes new rows upsets them).
        Item {
            objectName: "emojiGrid"
            Layout.row: picker.above ? 0 : 1
            Layout.fillWidth: true
            Layout.preferredHeight: picker.gridRows * picker.cell
            visible: picker.searching
            clip: true

            ListView {
                id: grid
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                height: picker.cell * 7
                model: emojis
                boundsBehavior: Flickable.StopAtBounds
                QQC2.ScrollBar.vertical: ThemedScrollBar {}
                WheelScroll { view: grid }
                delegate: Item {
                    id: row
                    required property string header
                    required property var cells
                    width: ListView.view.width
                    height: header !== "" ? headerLabel.implicitHeight + theme.smallSpacing * 2 : picker.cell
                    QQC2.Label {
                        id: headerLabel
                        visible: row.header !== ""
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: theme.smallSpacing
                        text: row.header
                        font.pixelSize: theme.smallTextSize
                        font.bold: true
                        color: theme.dim
                    }
                    Row {
                        visible: row.header === ""
                        Repeater {
                            model: row.cells
                            delegate: EmojiCell {
                                required property var modelData
                                width: picker.cell
                                height: picker.cell
                                emoji: modelData.emoji
                                key: modelData.key
                                custom: modelData.custom === true
                                tip: modelData.name
                                current: modelData.index === picker.selected && search.text !== ""
                                onClicked: picker.pick(modelData)
                            }
                        }
                    }
                }
            }
            QQC2.Label {
                anchors.centerIn: parent
                visible: picker.searching && emojis.count === 0
                text: qsTr("No emoji found")
                color: theme.faint
            }
        }
    }
}
