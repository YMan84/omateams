import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts

// The emoji picker, one for the window (Main.qml: app.pickEmoji): for a reaction (the React
// button, the add-reaction chip) and for the message box's emoji button. It opens at the button
// that asked for it, above it (below when there is no room), stretching away from the message
// when `towardStart` (own messages, whose buttons sit at the bubble's start). It opens small: the
// quick reactions, learned from use (`emojis.quick`), and the search, focused, so typing finds at
// once; the matches then show under it, the picker growing away from the button (Enter takes
// the first match, the arrows move, Esc closes). Every pick counts toward the quick reactions.
QQC2.Popup {
    id: picker
    objectName: "emojiPicker"

    // Called with (key, emoji) for the emoji picked.
    property var onPick: null
    property bool towardStart: false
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
    function show(anchor, towardStart, callback) {
        picker.onPick = callback
        picker.towardStart = towardStart
        picker.parent = anchor
        picker.x = towardStart ? anchor.width - picker.width : 0
        // Above when the picker fits there with its matches shown, else below.
        const top = anchor.mapToItem(null, 0, 0).y
        picker.above = top >= picker.height + picker.cell * 7 + theme.spacing * 2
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
    width: picker.cell * 8 + picker.padding * 2 + theme.spacing
    y: picker.above ? -height - theme.smallSpacing : (parent ? parent.height + theme.smallSpacing : 0)
    onOpened: {
        search.text = ""
        emojis.query = ""
        picker.selected = 0
        grid.positionViewAtBeginning()
        search.forceActiveFocus()
    }
    onClosed: {
        emojis.query = ""
        picker.parent = picker.home
    }
    property Item home: null
    Component.onCompleted: picker.home = picker.parent

    background: Rectangle { color: theme.panel; border.color: theme.line; radius: theme.radius }

    // The quick row and the search stay at the button: above it the matches show on top of them,
    // below it under them.
    contentItem: GridLayout {
        columns: 1
        rowSpacing: theme.smallSpacing

        // The quick reactions: the most used, first.
        Row {
            objectName: "emojiQuick"
            Layout.row: picker.above ? 1 : 0
            spacing: theme.smallSpacing
            Repeater {
                model: emojis.quick
                delegate: EmojiCell {
                    required property var modelData
                    width: Math.round(picker.cell * 1.15)
                    height: width
                    emoji: modelData.emoji
                    tip: modelData.name
                    big: true
                    onClicked: picker.pick(modelData)
                }
            }
        }

        InputField {
            id: search
            objectName: "emojiSearch"
            Layout.row: picker.above ? 2 : 1
            Layout.fillWidth: true
            glyph: "search"
            placeholderText: qsTr("Find an emoji")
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

        // Only while searching: opened, the picker is the quick row and the search alone. The frame
        // takes as many rows as the matches; the list in it keeps one height (resizing a list
        // while it takes new rows upsets them).
        Item {
            objectName: "emojiGrid"
            Layout.row: picker.above ? 0 : 2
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
