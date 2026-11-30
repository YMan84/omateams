#include "preferences.h"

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
    m_scrollSpeed = qBound(0.5, settings->value(QStringLiteral("scrollSpeed"), defaultScrollSpeed).toDouble(), 20.0);
    m_threadWidth = qBound(0, settings->value(QStringLiteral("threadWidth"), 0).toInt(), 10000);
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
    speed = qBound(0.5, std::round(speed * 100) / 100, 20.0);
    if (qFuzzyCompare(speed, m_scrollSpeed)) return;
    m_scrollSpeed = speed;
    open(m_file)->setValue(QStringLiteral("scrollSpeed"), speed);
    emit changed();
}
