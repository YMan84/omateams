import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import Omawarp

// A Teams meeting in the calendar: title, day and time from lists, length, and the people
// picked by searching them (as in the new-chat dialog).
ModalDialog {
    id: dialog
    title: qsTr("New meeting")
    preferredWidth: theme.textSize * 38
    acceptText: qsTr("Create")
    canAccept: subject.text.trim().length > 0

    // [{name, email}] chosen so far.
    property var invited: []
    property var days: []   // [{text, date}]
    property var times: []  // ["08:00", "08:30", ...]

    function pad(n) { return (n < 10 ? "0" : "") + n }
    onOpened: {
        const now = new Date()
        const d = []
        for (let i = 0; i < 14; ++i) {
            const date = new Date(now.getFullYear(), now.getMonth(), now.getDate() + i)
            const label = i === 0 ? qsTr("Today") : (i === 1 ? qsTr("Tomorrow") : Qt.formatDate(date, "ddd d MMM"))
            d.push({ text: label, date: date })
        }
        days = d
        const t = []
        for (let h = 7; h <= 20; ++h) { t.push(pad(h) + ":00"); t.push(pad(h) + ":30") }
        times = t
        subject.text = ""
        day.currentIndex = 0
        const nextSlot = pad(now.getHours() + (now.getMinutes() >= 30 ? 1 : 0)) + ":" + (now.getMinutes() >= 30 ? "00" : "30")
        startTime.currentIndex = Math.max(0, times.indexOf(nextSlot))
        length.currentIndex = 1
        invited = []
        search.text = ""
        subject.forceActiveFocus()
    }
    onAccepted: {
        const date = days[day.currentIndex].date
        const h = times[startTime.currentIndex].split(":")
        const start = new Date(date.getFullYear(), date.getMonth(), date.getDate(), parseInt(h[0]), parseInt(h[1]), 0, 0)
        const end = new Date(start.getTime() + length.model[length.currentIndex].minutes * 60000)
        backend.createMeeting(subject.text, start, end, invited.map(p => p.email))
    }

    Timer {
        id: debounce
        interval: 300
        onTriggered: backend.searchPeople(search.text)
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: theme.spacing

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: theme.spacing
            rowSpacing: theme.spacing
            QQC2.Label { text: qsTr("Title:"); Layout.alignment: Qt.AlignRight }
            InputField { id: subject; Layout.fillWidth: true; placeholderText: qsTr("Meeting subject") }
            QQC2.Label { text: qsTr("When:"); Layout.alignment: Qt.AlignRight }
            RowLayout {
                Layout.fillWidth: true
                spacing: theme.smallSpacing
                ThemedCombo { id: day; model: dialog.days; textRole: "text"; Layout.fillWidth: true }
                ThemedCombo { id: startTime; model: dialog.times; Layout.preferredWidth: theme.textSize * 7 }
                ThemedCombo {
                    id: length
                    textRole: "text"
                    Layout.preferredWidth: theme.textSize * 10
                    model: [{ text: qsTr("30 minutes"), minutes: 30 }, { text: qsTr("1 hour"), minutes: 60 }, { text: qsTr("1.5 hours"), minutes: 90 }, { text: qsTr("2 hours"), minutes: 120 }]
                }
            }
        }

        Divider { Layout.fillWidth: true; Layout.topMargin: theme.smallSpacing; Layout.bottomMargin: theme.smallSpacing }

        // Who is invited: click a name to remove it.
        QQC2.Label { text: qsTr("Invited"); font.bold: true }
        Flow {
            Layout.fillWidth: true
            spacing: theme.smallSpacing
            Repeater {
                model: dialog.invited
                TextButton {
                    required property var modelData
                    required property int index
                    text: modelData.name
                    glyph: "close"
                    onClicked: { const v = dialog.invited.slice(); v.splice(index, 1); dialog.invited = v }
                }
            }
            QQC2.Label { visible: dialog.invited.length === 0; text: qsTr("Nobody yet: search people below"); color: theme.dim }
        }

        InputField {
            id: search
            Layout.fillWidth: true
            glyph: "search"
            placeholderText: qsTr("Search people by name or email")
            onTextChanged: debounce.restart()
        }
        ThemedList {
            id: results
            Layout.fillWidth: true
            Layout.preferredHeight: theme.textSize * 14
            model: search.text.length >= 1 ? backend.peopleResults : []
            delegate: ListRow {
                id: person
                required property var modelData
                enabled: modelData.email !== "" && !dialog.invited.some(p => p.email === modelData.email)
                onClicked: {
                    dialog.invited = dialog.invited.concat([{ name: modelData.name, email: modelData.email }])
                    search.text = ""
                }
                contentItem: RowLayout {
                    spacing: theme.spacing
                    opacity: person.enabled ? 1 : 0.5
                    PresenceAvatar {
                        Layout.preferredWidth: theme.avatarSize
                        Layout.preferredHeight: theme.avatarSize
                        name: person.modelData.name
                        mri: person.modelData.mri
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        QQC2.Label { Layout.fillWidth: true; text: person.modelData.name; elide: Text.ElideRight }
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: person.modelData.email
                            visible: text.length > 0
                            font.pixelSize: theme.smallTextSize
                            color: theme.dim
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }
    }
}
