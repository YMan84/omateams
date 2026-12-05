#include "preferences.h"
#include "scrolling.h"

#include <QQmlEngine>
#include <QSettings>
#include <cmath>
#include <memory>

namespace {
std::unique_ptr<QSettings> open(const QString &file)
{
    return file.isEmpty() ? std::make_unique<QSettings>() : std::make_unique<QSettings>(file, QSettings::IniFormat);
}
}

Preferences::Preferences(const QString &file, QObject *parent) : QObject(parent), m_file(file)
{
    const auto settings = open(m_file);
    m_scrollSpeed = qBound(0.25, settings->value(QStringLiteral("scrollFactor"), defaultScrollSpeed).toDouble(), 4.0);
    m_threadWidth = qBound(0, settings->value(QStringLiteral("threadWidth"), 0).toInt(), 10000);
    m_lastConversation = settings->value(QStringLiteral("session/conversation")).toString();
    m_lastThread = settings->value(QStringLiteral("session/thread")).toString();
    // Teams' looks to start: the dot, and no picture beside my own messages.
    m_presenceStyle = settings->value(QStringLiteral("presenceStyle")).toString() == QLatin1String("ring") ? QStringLiteral("ring") : QStringLiteral("dot");
    m_showOwnAvatar = settings->value(QStringLiteral("showOwnAvatar"), false).toBool();
    m_agentCommand = settings->value(QStringLiteral("agent/command")).toString().trimmed();
}

void Preferences::setPresenceStyle(const QString &style)
{
    const QString value = style == QLatin1String("ring") ? QStringLiteral("ring") : QStringLiteral("dot");
    if (value == m_presenceStyle) return;
    m_presenceStyle = value;
    open(m_file)->setValue(QStringLiteral("presenceStyle"), value);
    emit changed();
}

void Preferences::setShowOwnAvatar(bool show)
{
    if (show == m_showOwnAvatar) return;
    m_showOwnAvatar = show;
    open(m_file)->setValue(QStringLiteral("showOwnAvatar"), show);
    emit changed();
}

void Preferences::setAgentCommand(const QString &command)
{
    const QString value = command.trimmed();
    if (value == m_agentCommand) return;
    m_agentCommand = value;
    open(m_file)->setValue(QStringLiteral("agent/command"), value);
    emit changed();
}

void Preferences::setLastConversation(const QString &id)
{
    if (id == m_lastConversation) return;
    m_lastConversation = id;
    open(m_file)->setValue(QStringLiteral("session/conversation"), id);
    emit changed();
}

void Preferences::setLastThread(const QString &id)
{
    if (id == m_lastThread) return;
    m_lastThread = id;
    open(m_file)->setValue(QStringLiteral("session/thread"), id);
    emit changed();
}

void Preferences::setThreadWidth(double width)
{
    const int value = qBound(0, int(std::lround(width)), 10000);
    if (value == m_threadWidth) return;
    m_threadWidth = value;
    open(m_file)->setValue(QStringLiteral("threadWidth"), value);
    emit changed();
}

void Preferences::setScrollSpeed(double speed)
{
    speed = qBound(0.25, std::round(speed * 100) / 100, 4.0);
    if (qFuzzyCompare(speed, m_scrollSpeed)) return;
    m_scrollSpeed = speed;
    open(m_file)->setValue(QStringLiteral("scrollFactor"), speed);
    emit changed();
}

void followScrollSpeed(QQmlEngine &engine, const Preferences &preferences)
{
    auto *scrolling = engine.singletonInstance<Scrolling *>("Omawarp", "Scrolling");
    if (!scrolling) return;
    scrolling->setSpeed(preferences.scrollSpeed());
    QObject::connect(&preferences, &Preferences::changed, scrolling, [scrolling, &preferences] { scrolling->setSpeed(preferences.scrollSpeed()); });
}
