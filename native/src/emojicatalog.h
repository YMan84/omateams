#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVector>
#include <functional>

// How often each emoji is used, for the quick reactions: every use adds a point, and points fade
// by half every 30 days, so the row follows what is used now. Teams' default reactions (👍 ❤️ 😆 😮)
// start with a small lasting head start, so the row holds still until a habit shows.
class EmojiUsage
{
public:
    static constexpr double kHalfLifeDays = 30.0;
    static const QStringList &defaults();

    void record(const QString &key, qint64 nowMs);
    // The `count` keys with the most points now, most first (ties: the defaults' order, then the key).
    QStringList top(int count, qint64 nowMs) const;
    double points(const QString &key, qint64 nowMs) const;

    // Stored as "points;ms" per key (QSettings group "emojiUsage").
    QHash<QString, QString> save() const;
    void load(const QHash<QString, QString> &saved);

private:
    struct Score {
        double points = 0;
        qint64 at = 0;
    };
    QHash<QString, Score> m_scores;
};

// The emoji of the reaction and composer picker: Teams' own list (data/emoticons.json, made by
// tools/update-emoticons.py), so a reaction is sent with an id every Teams client shows. As a
// list model it is the picker's grid: rows of up to kColumns emoji, under a header row per
// category; with a query, the matches only (name and keywords, the best first). `quick` is the
// learned quick reactions (EmojiUsage), kept in the app's settings. QML: the context property `emojis`.
class EmojiCatalog : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    // How many emoji the grid holds now (for keyboard moves and "nothing found").
    Q_PROPERTY(int count READ count NOTIFY queryChanged)
    // The quick reactions: [{key, emoji, name}], the most used first.
    Q_PROPERTY(QVariantList quick READ quick NOTIFY quickChanged)

public:
    static constexpr int kColumns = 8;
    static constexpr int kQuick = 4;
    static constexpr int kMaxMatches = 240;
    using Clock = std::function<qint64()>;

    enum Roles { HeaderRole = Qt::UserRole + 1, EmojiRole };

    // With a settings file given, the use counts go there (the tests); `now` is the clock.
    explicit EmojiCatalog(const QString &settingsFile = {}, Clock now = {}, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString query() const { return m_query; }
    void setQuery(const QString &query);
    int count() const { return int(m_shown.size()); }
    QVariantList quick() const;

    // The `index`th emoji of the grid now: {key, emoji, name, index}; empty when out of range.
    Q_INVOKABLE QVariantMap at(int index) const;
    // The grid row holding the `index`th emoji (for scrolling to it), or -1.
    Q_INVOKABLE int rowOf(int index) const;
    // An emoji was used (a reaction added, or put in a message): it counts toward the quick reactions.
    Q_INVOKABLE void recordUse(const QString &key);
    // The emoji for a reaction key, from the list ("" when not in it).
    Q_INVOKABLE QString emojiFor(const QString &key) const;
    int size() const { return int(m_all.size()); }

signals:
    void queryChanged();
    void quickChanged();

private:
    struct Entry {
        QString key, emoji, name, category;
        QString lowerName;
        QStringList nameWords, keywords;
    };
    struct Row {
        QString header;
        int first = 0; // into m_shown
        int count = 0;
    };
    void load();
    void rebuild();
    int score(const Entry &e, const QStringList &words) const;

    QString m_settingsFile;
    Clock m_now;
    QVector<Entry> m_all;
    QHash<QString, int> m_byKey;
    QVector<int> m_shown; // into m_all
    QVector<Row> m_rows;
    QString m_query;
    EmojiUsage m_usage;
};
