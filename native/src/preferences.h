// The scroll speed follows Omabraid's Preferences (the operator's own app).
#pragma once

#include <QObject>
#include <QString>

// The operator's settings that are not about the account, and where the window was left, kept in the app's settings file
// (~/.config/omateams/omateams.conf) and read from QML as `preferences`.
class Preferences : public QObject
{
    Q_OBJECT
    // How far a scroll moves a list, as a multiple of what the system sends. Qt Quick passes a
    // touchpad's movement on one to one, as the compositor scaled it; GTK apps and browsers multiply it
    // by their own factor, so one to one feels several times slower than the rest of the desktop.
    Q_PROPERTY(double scrollSpeed READ scrollSpeed WRITE setScrollSpeed NOTIFY changed)
    // The thread column's width as last dragged, in pixels; 0 when never dragged (the window's default).
    Q_PROPERTY(int threadWidth READ threadWidth WRITE setThreadWidth NOTIFY changed)
    // The conversation and channel thread open when the app was last used, reopened at start-up.
    Q_PROPERTY(QString lastConversation READ lastConversation WRITE setLastConversation NOTIFY changed)
    Q_PROPERTY(QString lastThread READ lastThread WRITE setLastThread NOTIFY changed)
    // How availability shows on every avatar: "dot" (Teams' dot in the corner, the default, as in
    // Teams) or "ring" (around the picture, presence-rings).
    Q_PROPERTY(QString presenceStyle READ presenceStyle WRITE setPresenceStyle NOTIFY changed)
    // My picture at the right of my messages (own-avatar-on-own-messages); off (the default, as in
    // Teams), my bubbles take its place.
    Q_PROPERTY(bool showOwnAvatar READ showOwnAvatar WRITE setShowOwnAvatar NOTIFY changed)
    // The command "Ask agent" runs on the open chat (agent-command-setting), `agent/command` in the
    // settings file; empty (the default) hides the button. Set by editing the file, read at start.
    Q_PROPERTY(QString agentCommand READ agentCommand NOTIFY changed)

public:
    // With a file given, that ini file is used instead of the app's settings (the tests).
    explicit Preferences(const QString &file = {}, QObject *parent = nullptr);

    // The scroll fine-tune omawarp's WheelScroll applies on top of the browsers' convention
    // (omawarp's decisions/touchpad-scrolling.md): 1 scrolls as the browsers do. Kept as
    // `scrollFactor`; the older `scrollSpeed`, a raw multiple of what Qt passed on, is not read.
    static constexpr double defaultScrollSpeed = 1.0;
    double scrollSpeed() const { return m_scrollSpeed; }
    // Kept within 0.25 to 4.
    void setScrollSpeed(double speed);
    int threadWidth() const { return m_threadWidth; }
    void setThreadWidth(double width);
    QString lastConversation() const { return m_lastConversation; }
    void setLastConversation(const QString &id);
    QString lastThread() const { return m_lastThread; }
    void setLastThread(const QString &id);
    QString presenceStyle() const { return m_presenceStyle; }
    // Anything but "ring" is "dot".
    void setPresenceStyle(const QString &style);
    bool showOwnAvatar() const { return m_showOwnAvatar; }
    void setShowOwnAvatar(bool show);
    QString agentCommand() const { return m_agentCommand; }
    // Only the tests set it; the operator edits the file.
    void setAgentCommand(const QString &command);

signals:
    void changed();

private:
    QString m_file;
    double m_scrollSpeed = defaultScrollSpeed;
    int m_threadWidth = 0;
    QString m_lastConversation;
    QString m_lastThread;
    QString m_presenceStyle = QStringLiteral("dot");
    bool m_showOwnAvatar = false;
    QString m_agentCommand;
};

class QQmlEngine;
// Makes omawarp's Scrolling (the speed its WheelScroll scrolls at, a singleton of the engine) follow
// scrollSpeed: set now and on every change. The Settings page keeps editing scrollSpeed here.
void followScrollSpeed(QQmlEngine &engine, const Preferences &preferences);

