#include "desktopintegration.h"
#include "presenceinfo.h"

#include "autostart.h"
#include "tray.h"

#include <QAction>
#include <QActionGroup>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QFile>
#include <QMenu>
#include <QPainter>
#include <QPen>
#include <QStandardPaths>

static const QString kIcon = QStringLiteral(":/OmaTeams/icon.svg");

DesktopIntegration::DesktopIntegration(QObject *parent) : QObject(parent), m_autostart(new Autostart(this))
{
    // Notification events (popup + sound per event, configurable in System Settings): the
    // .notifyrc must be where KNotifications looks; keep the user's copy up to date.
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/knotifications6");
    QDir().mkpath(dir);
    QFile bundled(QStringLiteral(":/OmaTeams/omateams.notifyrc"));
    QFile installed(dir + QStringLiteral("/omateams.notifyrc"));
    if (bundled.open(QIODevice::ReadOnly)) {
        const QByteArray wanted = bundled.readAll();
        QByteArray current;
        if (installed.open(QIODevice::ReadOnly)) { current = installed.readAll(); installed.close(); }
        if (current != wanted && installed.open(QIODevice::WriteOnly | QIODevice::Truncate)) { installed.write(wanted); installed.close(); }
    }

    // Leftovers of the app's earlier name (ac-teams-native).
    QFile::remove(dir + QStringLiteral("/ac-teams-native.notifyrc"));
    // Autostart entries written under the app's earlier ids (Kollega, ac-teams-native): replaced by
    // one under the current id, so the setting keeps working and switching it off removes
    // the right file.
    connect(m_autostart, &Autostart::enabledChanged, this, &DesktopIntegration::startAtLoginChanged);
    for (const char *legacyId : kLegacyDesktopIds) {
        const QString legacy = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/autostart/")
            + QString::fromLatin1(legacyId) + QStringLiteral(".desktop");
        if (QFile::exists(legacy)) { QFile::remove(legacy); setStartAtLogin(true); }
    }

    m_tray = new Tray(QIcon(kIcon), this);
    // Status submenu, as the official client's tray has; omawarp's Tray puts it above Quit.
    QMenu *status = m_tray->addMenu(tr("Status"));
    status->setIcon(QIcon::fromTheme(QStringLiteral("user-online")));
    auto *group = new QActionGroup(status);
    const QList<QPair<QString, QString>> choices{{QStringLiteral("Available"), tr("Available")}, {QStringLiteral("Busy"), tr("Busy")},
                                                 {QStringLiteral("DoNotDisturb"), tr("Do not disturb")}, {QStringLiteral("BeRightBack"), tr("Be right back")},
                                                 {QStringLiteral("Away"), tr("Away")}, {QStringLiteral("Offline"), tr("Appear offline")}};
    for (const auto &[value, label] : choices) {
        QAction *a = status->addAction(QIcon::fromTheme(PresenceInfo::presenceIcon(value)), label);
        a->setCheckable(true);
        a->setData(value);
        group->addAction(a);
        connect(a, &QAction::triggered, this, [this, value] { emit availabilityRequested(value); });
        m_statusActions << a;
    }
    update();
}

DesktopIntegration::~DesktopIntegration() = default;

QIcon DesktopIntegration::trayIcon(const QString &availability, int unread)
{
    // The app's icon (in its resources; a program without them, the tests, starts from a clear square).
    QIcon base(kIcon);
    if (base.isNull()) {
        for (int size : {22, 24, 32, 48, 64, 128}) {
            QPixmap clear(size, size);
            clear.fill(Qt::transparent);
            base.addPixmap(clear);
        }
    }
    const QIcon withPresence = PresenceInfo::iconWithPresence(base, availability);
    if (unread <= 0) return withPresence;
    QIcon icon;
    for (int size : {22, 24, 32, 48, 64, 128}) {
        QPixmap pm = withPresence.pixmap(size, size);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal d = size * 0.30;
        p.setPen(QPen(QColor(255, 255, 255), qMax(1.0, size / 16.0)));
        p.setBrush(QColor(0xc4, 0x31, 0x4b)); // Teams' notification red, whatever the theme (as the presence colors)
        p.drawEllipse(QRectF(size - d, 0, d, d));
        p.end();
        icon.addPixmap(pm);
    }
    return icon;
}

QString DesktopIntegration::toolTip() const
{
    return m_tray->toolTip();
}

void DesktopIntegration::update()
{
    m_icon = trayIcon(m_presence, m_unread);
    m_tray->setIcon(m_icon);
    QStringList parts{QStringLiteral("OmaTeams")};
    if (!m_presence.isEmpty()) parts << PresenceInfo::presenceText(m_presence);
    if (m_unread > 0) parts << (m_unread == 1 ? tr("1 unread chat") : tr("%1 unread chats").arg(m_unread));
    m_tray->setToolTip(parts.join(QStringLiteral(" · ")));
}

void DesktopIntegration::setPresence(const QString &availability)
{
    if (availability == m_presence) return;
    m_presence = availability;
    for (QAction *a : std::as_const(m_statusActions)) a->setChecked(a->data().toString() == availability);
    update();
}

void DesktopIntegration::setWindow(QWindow *window)
{
    m_window = window;
    m_tray->setWindow(window);
}

void DesktopIntegration::setUnreadCount(int count)
{
    if (count == m_unread) return;
    m_unread = count;
    update();

    // Task bar badge: the Unity LauncherEntry signal, which Plasma's task manager reads. It matches
    // the installed desktop file by id.
    QDBusMessage signal = QDBusMessage::createSignal(QStringLiteral("/omateams"),
                                                     QStringLiteral("com.canonical.Unity.LauncherEntry"), QStringLiteral("Update"));
    signal << QStringLiteral("application://%1.desktop").arg(QString::fromLatin1(kDesktopId))
           << QVariantMap{{QStringLiteral("count"), qint64(count)}, {QStringLiteral("count-visible"), count > 0}};
    QDBusConnection::sessionBus().send(signal);
}

bool DesktopIntegration::startAtLogin() const
{
    return m_autostart->enabled();
}

void DesktopIntegration::setStartAtLogin(bool enabled)
{
    m_autostart->setEnabled(enabled);
}
