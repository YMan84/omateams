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
    m_scrollSpeed = qBound(0.5, open(m_file)->value(QStringLiteral("scrollSpeed"), defaultScrollSpeed).toDouble(), 20.0);
}

void Preferences::setScrollSpeed(double speed)
{
    speed = qBound(0.5, std::round(speed * 100) / 100, 20.0);
    if (qFuzzyCompare(speed, m_scrollSpeed)) return;
    m_scrollSpeed = speed;
    open(m_file)->setValue(QStringLiteral("scrollSpeed"), speed);
    emit changed();
}
