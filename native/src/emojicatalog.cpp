#include "emojicatalog.h"

#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QSettings>
#include <QSet>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <memory>

Q_LOGGING_CATEGORY(lcEmoji, "omateams.emoji")

namespace {
constexpr double kDayMs = 24.0 * 60 * 60 * 1000;
// The head start of Teams' default reactions, in uses: an emoji used a few times lately passes them.
constexpr double kDefaultHeadStart = 2.0;
constexpr double kDefaultStep = 0.1;

std::unique_ptr<QSettings> open(const QString &file)
{
    return file.isEmpty() ? std::make_unique<QSettings>() : std::make_unique<QSettings>(file, QSettings::IniFormat);
}
} // namespace

const QStringList &EmojiUsage::defaults()
{
    static const QStringList keys{QStringLiteral("like"), QStringLiteral("heart"), QStringLiteral("laugh"), QStringLiteral("surprised"),
                                  QStringLiteral("sad")};
    return keys;
}

double EmojiUsage::points(const QString &key, qint64 nowMs) const
{
    double p = 0;
    if (const auto it = m_scores.constFind(key); it != m_scores.cend())
        p = it->points * std::pow(0.5, std::max<qint64>(0, nowMs - it->at) / (kHalfLifeDays * kDayMs));
    const qsizetype d = defaults().indexOf(key);
    if (d >= 0) p += kDefaultHeadStart - kDefaultStep * double(d);
    return p;
}

void EmojiUsage::record(const QString &key, qint64 nowMs)
{
    if (key.isEmpty()) return;
    const auto it = m_scores.constFind(key);
    const double before = it == m_scores.cend() ? 0 : it->points * std::pow(0.5, std::max<qint64>(0, nowMs - it->at) / (kHalfLifeDays * kDayMs));
    m_scores.insert(key, Score{before + 1.0, nowMs});
}

QStringList EmojiUsage::top(int count, qint64 nowMs) const
{
    QStringList keys = defaults();
    for (auto it = m_scores.cbegin(); it != m_scores.cend(); ++it)
        if (!keys.contains(it.key())) keys << it.key();
    std::stable_sort(keys.begin(), keys.end(), [&](const QString &a, const QString &b) {
        const double pa = points(a, nowMs), pb = points(b, nowMs);
        if (pa != pb) return pa > pb;
        const qsizetype da = defaults().indexOf(a), db = defaults().indexOf(b);
        if (da != db) return (da < 0 ? 1000 : da) < (db < 0 ? 1000 : db);
        return a < b;
    });
    return keys.mid(0, count);
}

QHash<QString, QString> EmojiUsage::save() const
{
    QHash<QString, QString> out;
    for (auto it = m_scores.cbegin(); it != m_scores.cend(); ++it)
        out.insert(it.key(), QString::number(it->points, 'g', 6) + QLatin1Char(';') + QString::number(it->at));
    return out;
}

void EmojiUsage::load(const QHash<QString, QString> &saved)
{
    m_scores.clear();
    for (auto it = saved.cbegin(); it != saved.cend(); ++it) {
        bool okPoints = false, okAt = false;
        const double p = it.value().section(QLatin1Char(';'), 0, 0).toDouble(&okPoints);
        const qint64 at = it.value().section(QLatin1Char(';'), 1, 1).toLongLong(&okAt);
        if (okPoints && okAt && p > 0) m_scores.insert(it.key(), Score{p, at});
    }
}

EmojiCatalog::EmojiCatalog(const QString &settingsFile, Clock now, QObject *parent)
    : QAbstractListModel(parent), m_settingsFile(settingsFile), m_now(std::move(now))
{
    if (!m_now) m_now = [] { return QDateTime::currentMSecsSinceEpoch(); };
    load();
    const auto settings = open(m_settingsFile);
    settings->beginGroup(QStringLiteral("emojiUsage"));
    QHash<QString, QString> saved;
    for (const QString &key : settings->childKeys()) saved.insert(key, settings->value(key).toString());
    m_usage.load(saved);
    rebuild();
}

void EmojiCatalog::load()
{
    Q_INIT_RESOURCE(data); // data/data.qrc is in the static library: kept only when asked for
    QFile file(QStringLiteral(":/OmaTeams/data/emoticons.json"));
    if (!file.open(QIODevice::ReadOnly)) {
        qCWarning(lcEmoji) << "the emoji list is missing from the resources";
        return;
    }
    const QJsonArray categories = QJsonDocument::fromJson(file.readAll()).object().value(QLatin1String("categories")).toArray();
    for (const auto &c : categories) {
        const QJsonObject category = c.toObject();
        const QString title = category.value(QLatin1String("title")).toString();
        for (const auto &e : category.value(QLatin1String("emoji")).toArray()) {
            const QJsonArray f = e.toArray();
            Entry entry;
            entry.key = f.at(0).toString();
            entry.emoji = f.at(1).toString();
            entry.name = f.at(2).toString();
            entry.category = title;
            entry.lowerName = entry.name.toLower();
            entry.nameWords = entry.lowerName.split(QLatin1Char(' '), Qt::SkipEmptyParts);
            entry.keywords = f.at(3).toString().split(QLatin1Char(' '), Qt::SkipEmptyParts);
            m_byKey.insert(entry.key, int(m_all.size()));
            m_all << entry;
        }
    }
    m_standard = int(m_all.size());
}

bool EmojiCatalog::isCustomKey(const QString &key)
{
    const qsizetype semicolon = key.indexOf(QLatin1Char(';'));
    return semicolon > 0 && semicolon < key.size() - 1 && key.count(QLatin1Char(';')) == 1;
}

QVector<EmojiCatalog::CustomEmoji> EmojiCatalog::parseCustomEmoji(const QJsonObject &reply)
{
    QVector<CustomEmoji> out;
    QSet<QString> seen;
    for (const auto &c : reply.value(QLatin1String("categories")).toArray())
        for (const auto &v : c.toObject().value(QLatin1String("emoticons")).toArray()) {
            const QJsonObject e = v.toObject();
            const QString key = e.value(QLatin1String("id")).toString();
            if (e.value(QLatin1String("isDeleted")).toBool() || !isCustomKey(key) || seen.contains(key)) continue;
            seen.insert(key);
            QString name = e.value(QLatin1String("shortcuts")).toArray().at(0).toString();
            if (name.isEmpty()) name = key.section(QLatin1Char(';'), 0, 0);
            const QJsonValue created = e.value(QLatin1String("createdOn"));
            out << CustomEmoji{key, name, created.isString() ? created.toString().toLongLong() : qint64(created.toDouble())};
        }
    std::stable_sort(out.begin(), out.end(), [](const CustomEmoji &a, const CustomEmoji &b) { return a.createdOn > b.createdOn; });
    return out;
}

void EmojiCatalog::setCustomEmoji(const QVector<CustomEmoji> &list)
{
    for (int i = m_standard; i < m_all.size(); ++i) m_byKey.remove(m_all[i].key);
    m_all.resize(m_standard);
    for (const CustomEmoji &c : list) {
        Entry entry;
        entry.key = c.key;
        entry.emoji = QLatin1Char(':') + c.name + QLatin1Char(':');
        entry.name = c.name;
        entry.category = tr("Custom");
        entry.lowerName = c.name.toLower();
        // "party-parrot" is found by "parrot" too.
        entry.nameWords = entry.lowerName.split(QRegularExpression(QStringLiteral("[-_ ]+")), Qt::SkipEmptyParts);
        entry.custom = true;
        m_byKey.insert(entry.key, int(m_all.size()));
        m_all << entry;
    }
    qCInfo(lcEmoji) << "organization emoji:" << list.size();
    rebuild();
    emit queryChanged();
}

void EmojiCatalog::setWithCustom(bool on)
{
    if (on == m_withCustom) return;
    const QVariantList before = quick();
    m_withCustom = on;
    rebuild();
    emit queryChanged();
    if (quick() != before) emit quickChanged();
}

QVariantMap EmojiCatalog::entryMap(const Entry &e) const
{
    return {{QStringLiteral("key"), e.key}, {QStringLiteral("emoji"), e.emoji}, {QStringLiteral("name"), e.name},
            {QStringLiteral("custom"), e.custom}};
}

int EmojiCatalog::score(const Entry &e, const QStringList &words) const
{
    int total = 0;
    for (const QString &w : words) {
        int best = 0;
        if (e.lowerName == w) best = 6;
        else if (e.lowerName.startsWith(w)) best = 5;
        else if (std::any_of(e.nameWords.cbegin(), e.nameWords.cend(), [&](const QString &n) { return n.startsWith(w); })) best = 4;
        else if (e.keywords.contains(w)) best = 3;
        else if (std::any_of(e.keywords.cbegin(), e.keywords.cend(), [&](const QString &k) { return k.startsWith(w); })) best = 2;
        else if (e.lowerName.contains(w) || e.key.startsWith(w)) best = 1;
        if (best == 0) return 0; // every word must match
        total += best;
    }
    return total;
}

void EmojiCatalog::rebuild()
{
    beginResetModel();
    m_shown.clear();
    m_rows.clear();
    const QStringList words = m_query.toLower().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (words.isEmpty()) {
        // Every emoji, by category, each under its header.
        QString category;
        for (int i = 0; i < m_all.size(); ++i) {
            if (!usable(m_all[i])) continue;
            if (m_all[i].category != category || m_rows.isEmpty()) {
                category = m_all[i].category;
                m_rows << Row{category, int(m_shown.size()), 0};
            }
            if (m_rows.constLast().header.isEmpty() == false || m_rows.constLast().count == kColumns)
                m_rows << Row{QString(), int(m_shown.size()), 0};
            m_shown << i;
            ++m_rows.last().count;
        }
    } else {
        QVector<QPair<int, int>> matches; // score, index
        for (int i = 0; i < m_all.size(); ++i)
            if (usable(m_all[i]))
                if (const int s = score(m_all[i], words)) matches << qMakePair(s, i);
        // The best first; among equals the shorter name ("Fire" before "Fire engine").
        std::stable_sort(matches.begin(), matches.end(), [this](const auto &a, const auto &b) {
            if (a.first != b.first) return a.first > b.first;
            return m_all[a.second].name.size() < m_all[b.second].name.size();
        });
        for (const auto &m : std::as_const(matches)) {
            if (m_shown.size() >= kMaxMatches) break;
            if (m_rows.isEmpty() || m_rows.constLast().count == kColumns) m_rows << Row{QString(), int(m_shown.size()), 0};
            m_shown << m.second;
            ++m_rows.last().count;
        }
    }
    endResetModel();
}

void EmojiCatalog::setQuery(const QString &query)
{
    if (query == m_query) return;
    m_query = query;
    rebuild();
    emit queryChanged();
}

int EmojiCatalog::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant EmojiCatalog::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size()) return {};
    const Row &row = m_rows[index.row()];
    if (role == HeaderRole) return row.header;
    if (role == EmojiRole) {
        QVariantList cells;
        for (int i = row.first; i < row.first + row.count; ++i) cells << at(i);
        return cells;
    }
    return {};
}

QHash<int, QByteArray> EmojiCatalog::roleNames() const
{
    return {{HeaderRole, "header"}, {EmojiRole, "cells"}};
}

QVariantMap EmojiCatalog::at(int index) const
{
    if (index < 0 || index >= m_shown.size()) return {};
    QVariantMap map = entryMap(m_all[m_shown[index]]);
    map.insert(QStringLiteral("index"), index);
    return map;
}

int EmojiCatalog::rowOf(int index) const
{
    for (int r = 0; r < m_rows.size(); ++r)
        if (m_rows[r].header.isEmpty() && index >= m_rows[r].first && index < m_rows[r].first + m_rows[r].count) return r;
    return -1;
}

QString EmojiCatalog::emojiFor(const QString &key) const
{
    const auto it = m_byKey.constFind(key);
    return it == m_byKey.cend() ? QString() : m_all[*it].emoji;
}

QVariantList EmojiCatalog::quick() const
{
    // The most used that can be picked here: an organization's emoji only for a reaction, and drawn
    // from its key alone (the list may not be in yet), as Teams does.
    QVariantList out;
    for (const QString &key : m_usage.top(int(m_usage.size()) + kQuick, m_now())) {
        if (out.size() == kQuick) break;
        if (const auto it = m_byKey.constFind(key); it != m_byKey.cend()) {
            if (usable(m_all[*it])) out << entryMap(m_all[*it]);
        } else if (m_withCustom && isCustomKey(key)) {
            const QString name = key.section(QLatin1Char(';'), 0, 0);
            out << QVariantMap{{QStringLiteral("key"), key}, {QStringLiteral("emoji"), QLatin1Char(':') + name + QLatin1Char(':')},
                               {QStringLiteral("name"), name}, {QStringLiteral("custom"), true}};
        }
    }
    return out;
}

void EmojiCatalog::recordUse(const QString &key)
{
    // Emoji of the list, and an organization's own (a reaction): nothing else counts.
    if (!m_byKey.contains(key) && !isCustomKey(key)) return;
    const QVariantList before = quick();
    m_usage.record(key, m_now());
    const auto settings = open(m_settingsFile);
    settings->beginGroup(QStringLiteral("emojiUsage"));
    const QHash<QString, QString> saved = m_usage.save();
    settings->setValue(key, saved.value(key));
    if (quick() != before) emit quickChanged();
}
