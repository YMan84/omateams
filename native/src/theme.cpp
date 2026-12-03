// Copied from omaci (MIT, Copyright (c) 2026 Jankees van Woezik), by way of Omabraid; its theme
// watching follows Omacut (MIT, David Heinemeier Hansson). The MIT notice is in
// LICENSES/omaci-MIT.txt.
#include "theme.h"
#include "presenceinfo.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <cmath>

// What the window looks like without Omarchy, and what a theme that leaves a color out falls back to.
static QVariantMap defaults()
{
    return {{"accent", "#FFD60A"}, {"background", "#0e0e10"}, {"foreground", "#e6e6e6"}, {"red", "#f87171"},
            {"green", "#4ade80"},  {"yellow", "#fbbf24"},     {"blue", "#7dd3fc"},       {"magenta", "#a5b4fc"}};
}

static double luminance(const QColor &c)
{
    auto linear = [](double v) { return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4); };
    return .2126 * linear(c.redF()) + .7152 * linear(c.greenF()) + .0722 * linear(c.blueF());
}

Theme::Theme(const QString &directory, QObject *parent)
    : QObject(parent),
      m_directory(directory.isEmpty() ? QDir::homePath() + "/.local/state/omarchy/current" : directory),
      m_colors(defaults()),
      m_desktop(directory.isEmpty())
{
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(80);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_debounce.start(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_debounce.start(); });
    connect(&m_debounce, &QTimer::timeout, this, &Theme::reload);
    reload();
}

int Theme::readBaseSize(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return 0;
    bool inFont = false;
    static const QRegularExpression size("^base-size\\s*=\\s*(\\d+)");
    for (const auto &raw : QString::fromUtf8(file.readAll()).split('\n')) {
        const auto line = raw.trimmed();
        if (line.startsWith('[')) inFont = line == "[font]";
        const auto match = size.match(line);
        if (inFont && match.hasMatch()) return match.captured(1).toInt();
    }
    return 0;
}

// Hyprland is asked when the app starts and whenever the theme changes, which is when its rounding
// does. Without Hyprland the corners stay sharp.
void Theme::askRounding()
{
    const auto hyprctl = QStandardPaths::findExecutable("hyprctl");
    if (!m_desktop || hyprctl.isEmpty()) return;
    auto *process = new QProcess(this);
    connect(process, &QProcess::finished, this, [this, process] {
        const auto answer = QJsonDocument::fromJson(process->readAllStandardOutput()).object();
        process->deleteLater();
        if (answer.contains("int")) setRadius(qBound(0, answer.value("int").toInt(), 24));
    });
    connect(process, &QProcess::errorOccurred, process, &QObject::deleteLater);
    process->start(hyprctl, {"getoption", "decoration:rounding", "-j"});
}

void Theme::setRadius(int radius)
{
    if (radius == m_radius) return;
    m_radius = radius;
    emit changed();
}

QVariantMap Theme::readColors(const QString &path)
{
    QVariantMap colors;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return colors;
    static const QRegularExpression expression("^\\s*([A-Za-z_]+)\\s*=\\s*[\"']?(#[0-9a-fA-F]{6})[\"']?",
                                               QRegularExpression::MultilineOption);
    auto matches = expression.globalMatch(QString::fromUtf8(file.readAll()));
    while (matches.hasNext()) {
        const auto match = matches.next();
        colors.insert(match.captured(1), match.captured(2));
    }
    return colors;
}

QColor Theme::mix(const QColor &from, const QColor &to, double amount)
{
    return QColor::fromRgbF(from.redF() + (to.redF() - from.redF()) * amount, from.greenF() + (to.greenF() - from.greenF()) * amount,
                            from.blueF() + (to.blueF() - from.blueF()) * amount);
}

// Black or white, whichever reads on the accent (WCAG relative luminance).
QColor Theme::accentForeground() const
{
    return luminance(QColor(accent())) > .179 ? QColor(Qt::black) : QColor(Qt::white);
}

bool Theme::light() const
{
    return luminance(QColor(background())) > .4;
}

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

void Theme::reload()
{
    const auto paths = m_watcher.files() + m_watcher.directories();
    if (!paths.isEmpty()) m_watcher.removePaths(paths);

    // A theme switch replaces symlinks and files, so watch the parents too and re-arm after every
    // change. Watching the nearest existing ancestor means installing Omarchy later works without
    // restarting the app.
    QString ancestor = m_directory;
    while (!QFileInfo::exists(ancestor) && ancestor != "/") ancestor = QFileInfo(ancestor).absolutePath();
    QStringList candidates{ancestor, QFileInfo(ancestor).absolutePath(), m_directory, m_directory + "/theme",
                           m_directory + "/theme/colors.toml"};
    candidates.removeDuplicates();
    for (const auto &path : candidates)
        if (QFileInfo::exists(path)) m_watcher.addPath(path);

    auto colors = defaults();
    const auto read = readColors(m_directory + "/theme/colors.toml");
    // A theme that sets its own background but not its own text gets text that reads on it, not
    // the fallback's.
    if (read.contains("background") && !read.contains("foreground"))
        colors["foreground"] = luminance(QColor(read["background"].toString())) > .4 ? "#1a1a1a" : "#e6e6e6";
    for (auto it = read.cbegin(); it != read.cend(); ++it) colors.insert(it.key(), it.value());
    // The monospace font fontconfig hands out is the one Omarchy's font setting writes, and the
    // shell's base size (12 unless changed) is what "text size" on the desktop moves. The user's own
    // shell.toml wins over the theme's.
    const auto font = QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
    int base = m_desktop ? readBaseSize(QDir::homePath() + "/.config/omarchy/shell.toml") : 0;
    if (!base) base = readBaseSize(m_directory + "/theme/shell.toml");
    if (!base) base = 12;
    const int textSize = qBound(9, int(std::lround(base * 13.0 / 12.0)), 40);

    if (colors != m_colors || font != m_font || textSize != m_textSize) {
        m_colors = colors;
        m_font = font.isEmpty() ? QString("monospace") : font;
        m_textSize = textSize;
        emit changed();
    }
    askRounding();
}
