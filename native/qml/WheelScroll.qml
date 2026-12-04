import QtQuick

// Scrolling by what the system sends, times the operator's scroll speed (from Omabraid's
// WheelScroll). Qt Quick's Flickable turns wheel and touchpad events into flicks with a speed and
// momentum of its own, which feels several times slower than GTK apps and browsers. This moves the
// view by a touchpad's pixels as the compositor scaled them, or a mouse wheel's notches as
// Qt.styleHints.wheelScrollLines lines each, times preferences.scrollSpeed, with no momentum after.
// Put one inside each Flickable or ListView, with `view` set.
WheelHandler {
    id: wheel
    required property Flickable view
    // How tall a line is, for a mouse wheel's notches.
    property real lineHeight: theme.textSize * 1.6

    target: null
    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
    // After each wheel or touchpad move of the view (it moves contentY itself: no movementStarted).
    signal scrolled()

    onWheel: event => {
        const pixels = event.pixelDelta.x !== 0 || event.pixelDelta.y !== 0
        const lines = Qt.styleHints.wheelScrollLines
        const speed = preferences.scrollSpeed
        let dx = (pixels ? event.pixelDelta.x : event.angleDelta.x / 120 * lines * wheel.lineHeight) * speed
        let dy = (pixels ? event.pixelDelta.y : event.angleDelta.y / 120 * lines * wheel.lineHeight) * speed
        if ((event.modifiers & Qt.ShiftModifier) && dx === 0) {
            dx = dy
            dy = 0
        }
        const v = wheel.view
        // The same bounds as the Flickable's own, margins included.
        const top = v.originY - v.topMargin
        const bottom = Math.max(top, v.originY + v.contentHeight + v.bottomMargin - v.height)
        const right = Math.max(v.originX, v.originX + v.contentWidth - v.width)
        v.contentY = Math.max(top, Math.min(bottom, v.contentY - dy))
        v.contentX = Math.max(v.originX, Math.min(right, v.contentX - dx))
        event.accepted = true
        wheel.scrolled()
    }
}
