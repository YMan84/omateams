#pragma once

#include <QIcon>
#include <QObject>
#include <QPointer>
#include <QWindow>

class QAction;
class Tray;
class Autostart;

// The desktop around the window: the tray icon (omawarp's Tray: a left click shows or hides the
// window, closing the window hides it while the icon is in a tray, Quit ends the app; here also a
// Status submenu, and the presence and unread chats drawn into the icon), the unread badge on the
// task bar entry, and start at login (omawarp's Autostart).
class DesktopIntegration : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool startAtLogin READ startAtLogin WRITE setStartAtLogin NOTIFY startAtLoginChanged)

public:
    static constexpr auto kDesktopId = "omateams";
    // Ids the app had before; their autostart entries are moved to kDesktopId.
    static constexpr const char *kLegacyDesktopIds[] = {"io.github.andreacimino.kollega", "org.ac.teams.native"};

    explicit DesktopIntegration(QObject *parent = nullptr);
    ~DesktopIntegration() override;
    void setWindow(QWindow *window);
    // Chats with unread messages: a red dot in the tray icon, the tooltip, the task bar badge.
    void setUnreadCount(int count);
    // Own presence ("Available", "Busy", "DoNotDisturb", "BeRightBack", "Away", "Offline",
    // "InACall"...): a dot on the tray icon, the tooltip, and the checked entry of the tray's
    // Status submenu.
    void setPresence(const QString &availability);
    bool startAtLogin() const;
    void setStartAtLogin(bool enabled);

    // The tray icon for a presence and a count of unread chats: the app's icon with the presence's
    // dot at the bottom right and, with unread chats, a red dot at the top right, drawn into the
    // pixmap at every size the bar may ask for (the tray has no "needs attention" state).
    static QIcon trayIcon(const QString &availability, int unread);
    // For the tests: the tray, its tooltip and the icon it was given last.
    const Tray *tray() const { return m_tray; }
    QString toolTip() const;
    QIcon icon() const { return m_icon; }

signals:
    void startAtLoginChanged();
    // The user picked a status in the tray menu.
    void availabilityRequested(const QString &availability);

private:
    void update();

    Tray *m_tray = nullptr;
    Autostart *m_autostart = nullptr;
    QPointer<QWindow> m_window;
    int m_unread = -1;
    QString m_presence;
    QIcon m_icon;
    QList<QAction *> m_statusActions; // data(): the availability each one sets
};
