import QtQuick
import QtQuick.Window
import QtWebEngine

// Microsoft's sign-in page. The window closes by itself once the sign-in is done (see main.cpp).
Window {
    id: win
    visible: true
    width: 540
    height: 760
    title: qsTr("Sign in to Microsoft Teams")
    color: "white"
    onClosing: bridge.cancelled()

    // The Microsoft session lives in this profile, so the next silent run can renew the sign-in.
    WebEngineProfile {
        id: profile
        storageName: "session"
        offTheRecord: false
        persistentCookiesPolicy: WebEngineProfile.ForcePersistentCookies
    }

    WebEngineView {
        anchors.fill: parent
        profile: profile
        url: bridge.url
        onNavigationRequested: function (request) {
            const target = request.url.toString()
            if (target.indexOf(bridge.redirect) === 0) {
                // Stop here: the page behind the return address must not load.
                request.action = WebEngineNavigationRequest.IgnoreRequest
                bridge.finished(target)
            }
        }
        // Anything that wants a window of its own stays in this one.
        onNewWindowRequested: function (request) { url = request.requestedUrl }
    }

    // A silent run has no window to wait for: Microsoft answers at once or not at all.
    Timer {
        running: bridge.silent
        interval: 30000
        onTriggered: bridge.timedOut()
    }
}
