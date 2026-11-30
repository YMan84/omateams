#pragma once

#include <QString>

// How the window behaves while the app connects: the decisions about what it shows, without the
// network (tested in tst_connection). The app opens on the cached chat list and connects in the
// background; only without a session at all is the login page shown.
namespace Connection {

// The login page instead of the (cached) chat list. `signedOut` is true while there is no session
// (signed out, or a sign-in under way). A session that ended while the app ran keeps the list with a
// "Sign in again" banner, unless a device code must be shown, which only the login page can.
bool showLoginPage(bool signedOut, bool sessionEnded, bool showingDeviceCode);

// Seconds before the next try after the attempt-th failed connection: quick at first, then every 30.
int retryDelaySecs(int attempt);

// A request refused by the client only because the connection is not up yet (it has no chat token):
// not a failure of the connection, nothing to retry.
bool isNotConnectedYet(const QString &clientMessage);

// The line at the bottom of the window: what the backend is doing while it connects, that it is
// offline and trying again, or nothing once it is connected and the chat list has been fetched.
// A session that ended has a banner instead.
QString statusLine(bool connecting, bool listLoaded, bool offline, bool sessionEnded, const QString &status);

}
