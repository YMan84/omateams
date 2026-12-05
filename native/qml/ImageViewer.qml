import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import QtQuick.Window
import Omawarp

// A picture from a chat shown inside the app, over the window: wheel or buttons to zoom,
// drag to move, double click to switch between fit and full size, Esc or a click outside to close.
// The message's copy shows at once (Teams' "imgo" view, at most 800 px); its full resolution
// ("imgpsh_fullsize", what Teams' own viewer shows: OST docs/spec/message-types.md) is fetched and
// laid over it once it is in. A picture pixel is a screen pixel: at "fit" a picture is never
// stretched past its own size, on a 2x screen too.
QQC2.Popup {
    id: viewer
    property string source          // the local file URL
    property string remoteUrl       // the picture's address in Teams, for "Save image"
    property bool animated: false   // a GIF: it plays, and no full-resolution view is laid over it
    // The full-resolution view of a Teams picture (empty for other pictures), and its local file
    // once downloaded (the media cache fetches it; mediaRevision says when).
    property string fullRemote: ""
    readonly property string fullSource: { backend.mediaRevision; return viewer.fullRemote !== "" ? backend.mediaUrl(viewer.fullRemote) : "" }
    property real zoom: 1.0         // 1.0 = fits the window
    readonly property real minZoom: 1.0
    readonly property real maxZoom: 8.0

    parent: QQC2.Overlay.overlay
    anchors.centerIn: parent
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    modal: true
    padding: 0
    closePolicy: QQC2.Popup.CloseOnEscape
    background: Rectangle { color: Qt.rgba(0, 0, 0, 0.88) }

    function show(url, remote) {
        source = url
        remoteUrl = remote || ""
        animated = remoteUrl !== "" && backend.mediaAnimated(remoteUrl)
        fullRemote = !animated && remoteUrl.indexOf("/views/imgo") >= 0 ? remoteUrl.replace("/views/imgo", "/views/imgpsh_fullsize") : ""
        glide.stop()
        zoom = 1.0
        open()
    }
    // The keys and buttons glide to their zoom: each frame is a setZoom around the same point, so
    // that point stays put as with the wheel. Another press while gliding goes on from where it was
    // heading; the wheel and a touchpad stop a glide and zoom at once.
    readonly property real glideTarget: glide.running ? glide.to : zoom
    readonly property bool gliding: glide.running
    property real glideZoom: 1.0
    property point glideAt
    onGlideZoomChanged: if (glide.running) setZoom(glideZoom, glideAt.x, glideAt.y)
    NumberAnimation { id: glide; target: viewer; property: "glideZoom"; duration: 150; easing.type: Easing.OutCubic }
    function glideZoomTo(value, cx, cy) {
        const next = Math.max(minZoom, Math.min(maxZoom, value))
        glide.stop()
        if (next === zoom) return
        glideAt = Qt.point(cx, cy)
        glide.from = zoom
        glide.to = next
        glide.start()
    }
    function glideBy(factor) { glideZoomTo(glideTarget * factor, flick.width / 2, flick.height / 2) }

    function setZoom(value, cx, cy) {
        const old = zoom
        const next = Math.max(minZoom, Math.min(maxZoom, value))
        if (next === old || picture.width <= 0 || picture.height <= 0) { zoom = next; return }
        // Keep the picture's point under (cx, cy in the view) where it was, as a fraction of the
        // picture (it sits centered while smaller than the view, at the content's corner once bigger).
        const fx = (flick.contentX + cx - picture.x) / picture.width
        const fy = (flick.contentY + cy - picture.y) / picture.height
        zoom = next // the picture's size and place follow at once
        // Straight to a place inside the bounds: placing it outside and letting the Flickable
        // return (returnToBounds) animated, and the picture bounced to a corner and back.
        flick.contentX = Math.max(0, Math.min(flick.contentWidth - flick.width, fx * picture.width + picture.x - cx))
        flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, fy * picture.height + picture.y - cy))
    }

    focus: true
    contentItem: Item {
        focus: true
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Plus || event.key === Qt.Key_Equal) { viewer.glideBy(1.4); event.accepted = true }
            else if (event.key === Qt.Key_Minus) { viewer.glideBy(1 / 1.4); event.accepted = true }
            else if (event.key === Qt.Key_0) { viewer.glideZoomTo(1.0, flick.width / 2, flick.height / 2); event.accepted = true }
        }
        Flickable {
            id: flick
            objectName: "viewerFlick"
            anchors.fill: parent
            clip: true
            contentWidth: Math.max(width, picture.width)
            contentHeight: Math.max(height, picture.height)
            boundsBehavior: Flickable.StopAtBounds
            interactive: viewer.zoom > 1.0

            // A click outside the picture closes; a double click switches between fit and 2.5 times.
            // Inside the Flickable, under the picture: once zoomed in, the Flickable (draggable then)
            // took every press, and a handler behind it never saw a click. A drag still pans.
            Item {
                width: flick.contentWidth
                height: flick.contentHeight
                TapHandler {
                    onTapped: (point, button) => {
                        const p = picture.mapFromItem(null, point.scenePosition.x, point.scenePosition.y)
                        if (p.x < 0 || p.y < 0 || p.x > picture.width || p.y > picture.height) viewer.close()
                    }
                    onDoubleTapped: (point, button) => {
                        const v = flick.mapFromItem(null, point.scenePosition.x, point.scenePosition.y)
                        viewer.glideZoomTo(viewer.glideTarget > 1.01 ? 1.0 : 2.5, v.x, v.y)
                    }
                }
            }

            Item {
                id: picture
                objectName: "viewerPicture"
                // The picture shown: the full resolution once in, the message's copy until then.
                readonly property Image shown: viewer.animated ? movie : (full.status === Image.Ready ? full : small)
                readonly property int status: shown.status
                // Its own size in the window's units: one picture pixel per screen pixel.
                readonly property real naturalWidth: shown.implicitWidth / Screen.devicePixelRatio
                readonly property real naturalHeight: shown.implicitHeight / Screen.devicePixelRatio
                readonly property real fitScale: status === Image.Ready && naturalWidth > 0
                    ? Math.min(flick.width / naturalWidth, flick.height / naturalHeight, 1) : 1
                width: naturalWidth * fitScale * viewer.zoom
                height: naturalHeight * fitScale * viewer.zoom
                x: Math.max(0, (flick.contentWidth - width) / 2)
                y: Math.max(0, (flick.contentHeight - height) / 2)
                AnimatedImage {
                    id: movie
                    objectName: "viewerGif"
                    anchors.fill: parent
                    source: viewer.animated ? viewer.source : ""
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                    playing: viewer.opened && Qt.application.state === Qt.ApplicationActive
                }
                Image {
                    id: small
                    anchors.fill: parent
                    source: viewer.animated ? "" : viewer.source
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                    mipmap: true // a big picture made small stays clean
                    asynchronous: true
                    visible: full.status !== Image.Ready
                }
                Image {
                    id: full
                    objectName: "viewerFullPicture"
                    anchors.fill: parent
                    source: viewer.fullSource
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                    mipmap: true
                    asynchronous: true
                    visible: status === Image.Ready
                }
            }
            Spinner { anchors.centerIn: parent; running: picture.status === Image.Loading }
        }

        // Wheel zooms around the cursor.
        // By how far it moved: a mouse wheel's notch is 15%, and a touchpad's fingers zoom as much
        // over half the distance that scrolls a list one notch at 1x (WheelScroll without the scroll
        // speed; the whole distance felt slow). A fixed step per event zoomed far too fast on a
        // touchpad, which sends many small ones.
        WheelHandler {
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            onWheel: event => {
                const notch = Qt.styleHints.wheelScrollLines * theme.textSize * 1.6 / 2
                const notches = event.pixelDelta.y !== 0 ? event.pixelDelta.y / notch : event.angleDelta.y / 120
                if (notches === 0) return
                glide.stop()
                viewer.setZoom(viewer.zoom * Math.pow(1.15, notches), point.position.x, point.position.y)
            }
        }

        // The buttons are white on the dark veil, whatever the theme.
        RowLayout {
            anchors { top: parent.top; right: parent.right; margins: theme.largeSpacing }
            spacing: theme.smallSpacing
            IconButton {
                glyph: "zoom-out"; tint: "white"; tip: qsTr("Zoom out")
                enabled: viewer.glideTarget > viewer.minZoom
                onClicked: viewer.glideBy(1 / 1.4)
            }
            IconButton {
                glyph: "zoom-in"; tint: "white"; tip: qsTr("Zoom in")
                enabled: viewer.glideTarget < viewer.maxZoom
                onClicked: viewer.glideBy(1.4)
            }
            IconButton { glyph: "fit"; tint: "white"; tip: qsTr("Fit to window"); onClicked: viewer.glideZoomTo(1.0, flick.width / 2, flick.height / 2) }
            IconButton {
                glyph: "save"; tint: "white"; tip: qsTr("Save image")
                visible: viewer.remoteUrl !== ""
                // The full resolution, as Teams saves a picture.
                onClicked: backend.saveImage(viewer.fullRemote !== "" ? viewer.fullRemote : viewer.remoteUrl)
            }
            IconButton { glyph: "close"; tint: "white"; tip: qsTr("Close"); onClicked: viewer.close() }
        }
    }
}
