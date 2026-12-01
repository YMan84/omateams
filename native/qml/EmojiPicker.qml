import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts

// The emoji picker, one for the window (Main.qml: app.pickEmoji): for a reaction (the React
// button, the add-reaction chip) and for the message box's emoji button. It opens at the button
// that asked for it, above it (below when there is no room), stretching away from the message
// when `towardStart` (own messages, whose buttons sit at the bubble's start). Top: the quick
// reactions, learned from use (`emojis.quick`); then the search, focused, so typing finds at
// once (Enter takes the first match, the arrows move, Esc closes); then Teams' emoji by
// category, or the matches. Every pick counts toward the quick reactions.
QQC2.Popup {
    id: picker
    objectName: "emojiPicker"

    // Called with (key, emoji) for the emoji picked.
    property var onPick: null
    property bool towardStart: false
    property int selected: 0 // in emojis' grid, for the keyboard

    readonly property real cell: Math.round(theme.controlHeight * 1.15)

    // Opens at `anchor` (an item); `callback(key, emoji)` gets the pick.
    function show(anchor, towardStart, callback) {
        picker.onPick = callback
        picker.towardStart = towardStart
        picker.parent = anchor
        picker.x = towardStart ? anchor.width - picker.width : 0
        const top = anchor.mapToItem(null, 0, 0).y
        picker.y = top >= picker.height + theme.spacing ? -picker.height - theme.smallSpacing : anchor.height + theme.smallSpacing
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

    contentItem: ColumnLayout {
        spacing: theme.smallSpacing

        // The quick reactions: the most used, first.
        Row {
            objectName: "emojiQuick"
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

        ListView {
            id: grid
            objectName: "emojiGrid"
            Layout.fillWidth: true
            Layout.preferredHeight: picker.cell * 7
            clip: true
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
            QQC2.Label {
                anchors.centerIn: parent
                visible: emojis.count === 0
                text: qsTr("No emoji found")
                color: theme.faint
            }
        }
    }
}
