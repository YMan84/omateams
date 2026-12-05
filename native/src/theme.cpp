// OmaTeams' theme: omawarp's WarpTheme and the colors only a chat needs (theme.h).
#include "theme.h"
#include "presenceinfo.h"

#include <QCryptographicHash>
#include <QtQml/qqmlextensionplugin.h>

// omawarp's QML module (its components, `import Omawarp`) is a static plugin: imported here, in a file
// the app and every test link, so it is registered wherever a window is loaded.
Q_IMPORT_QML_PLUGIN(OmawarpPlugin)

QColor Theme::presenceColor(const QString &availability) const
{
    static const QStringList available{"Available", "AvailableIdle"};
    static const QStringList busy{"Busy", "BusyIdle", "DoNotDisturb", "InACall", "InAConferenceCall", "InAMeeting", "Presenting", "Focusing",
                                  "UrgentInterruptionsOnly"};
    static const QStringList away{"Away", "BeRightBack"};
    // Teams' colors, not the theme's green, red and yellow: a theme may make its green orange
    // (`fixed-presence-colors`). Offline and unknown stay the theme's faint gray.
    if (available.contains(availability)) return PresenceInfo::availableColor();
    if (busy.contains(availability)) return PresenceInfo::busyColor();
    if (away.contains(availability)) return PresenceInfo::awayColor();
    return faint();
}

QString Theme::presenceSymbol(const QString &availability)
{
    const QString p = availability.toLower();
    if (p == QLatin1String("available") || p == QLatin1String("availableidle")) return QStringLiteral("presence-available");
    if (p == QLatin1String("away") || p == QLatin1String("berightback")) return QStringLiteral("presence-away");
    if (p == QLatin1String("donotdisturb") || p == QLatin1String("presenting") || p == QLatin1String("focusing")
        || p == QLatin1String("urgentinterruptionsonly"))
        return QStringLiteral("presence-dnd");
    if (p == QLatin1String("outofoffice")) return QStringLiteral("presence-oof");
    if (p == QLatin1String("offline")) return QStringLiteral("presence-offline");
    return {}; // busy, in a call or a meeting: the plain dot; anything unknown too
}

bool Theme::presenceOutlined(const QString &availability)
{
    const QString symbol = presenceSymbol(availability);
    return symbol == QLatin1String("presence-offline") || symbol == QLatin1String("presence-oof");
}

int Theme::hashHue(const QString &name)
{
    // Any hash gives a color; this one gives the same one on every start.
    const auto digest = QCryptographicHash::hash(name.trimmed().toLower().toUtf8(), QCryptographicHash::Md5);
    return (quint8(digest[0]) << 8 | quint8(digest[1])) % 360;
}

QColor Theme::person(const QString &name) const
{
    return QColor::fromHslF(hashHue(name) / 360.0, 0.45, light() ? 0.42 : 0.62);
}
