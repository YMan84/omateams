// The emoji picker's list (src/emojicatalog.cpp): Teams' list loaded from the resources with
// reaction keys Teams shows, the grid by category, search by name and keywords with the best
// first, and the quick reactions learned from use (points that fade by half in 30 days, Teams'
// defaults with a head start), kept across a restart. The clock is the test's.
#include "emojicatalog.h"

#include <QTemporaryDir>
#include <QtTest>

namespace {
constexpr qint64 kDay = 24LL * 60 * 60 * 1000;
QStringList keys(const QVariantList &list)
{
    QStringList out;
    for (const auto &v : list) out << v.toMap().value("key").toString();
    return out;
}
QStringList shownKeys(const EmojiCatalog &c, int n)
{
    QStringList out;
    for (int i = 0; i < n && i < c.count(); ++i) out << c.at(i).value("key").toString();
    return out;
}
} // namespace

class EmojiCatalogTest : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;
    qint64 m_now = 1'780'000'000'000;
    QString settings() const { return m_dir.filePath("settings.ini"); }

private slots:
    void init() { QFile::remove(settings()); }

    void teamsListWithTheKeysReactionsAreSentWith()
    {
        EmojiCatalog c(settings(), [this] { return m_now; });
        QVERIFY(c.size() > 1500);
        QCOMPARE(c.emojiFor("like"), QString("👍"));        // Teams' "yes" goes out as "like"
        QCOMPARE(c.emojiFor("heart"), QString("❤️"));
        QCOMPARE(c.emojiFor("starMSER"), QString("⭐"));
        QVERIFY(c.emojiFor("yes").isEmpty());
        QCOMPARE(c.emojiFor("cwl"), QString("😂"));              // Teams' own ids: "Crying with laughter"
        QCOMPARE(c.emojiFor("1f389_partypopper"), QString("🎉"));
        // The grid: a header row per category, then rows of up to 8.
        QCOMPARE(c.data(c.index(0), EmojiCatalog::HeaderRole).toString(), QString("Smilies"));
        QCOMPARE(c.data(c.index(1), EmojiCatalog::EmojiRole).toList().size(), EmojiCatalog::kColumns);
        QCOMPARE(c.count(), c.size());
        QCOMPARE(c.rowOf(0), 1);
        QCOMPARE(c.rowOf(8), 2);
    }

    void searchFindsByNameAndKeywordsBestFirst()
    {
        EmojiCatalog c(settings(), [this] { return m_now; });
        c.setQuery("fire");
        QCOMPARE(c.at(0).value("key").toString(), QString("fire"));   // the exact name before "Fire engine"
        QVERIFY(c.count() > 1);
        c.setQuery("thumbs up");
        QVERIFY(shownKeys(c, 3).contains("like"));
        c.setQuery("party");                                    // a keyword, not in the name
        QVERIFY(c.count() > 0);
        c.setQuery("lol");
        QVERIFY(c.count() > 0);
        c.setQuery("zzzqqq");
        QCOMPARE(c.count(), 0);
        QCOMPARE(c.rowCount(), 0);
        QVERIFY(c.at(0).isEmpty());
        c.setQuery("");
        QCOMPARE(c.count(), c.size());
    }

    void quickReactionsStartAsTeamsDefaultsAndFollowUse()
    {
        EmojiCatalog c(settings(), [this] { return m_now; });
        QCOMPARE(keys(c.quick()), (QStringList{"like", "heart", "laugh", "surprised"}));
        QSignalSpy changed(&c, &EmojiCatalog::quickChanged);
        // One use of 🔥 does not push a default out yet; a few do, and it leads after enough.
        c.recordUse("fire");
        QCOMPARE(keys(c.quick()), (QStringList{"like", "heart", "laugh", "surprised"}));
        c.recordUse("fire");
        c.recordUse("fire");
        QVERIFY(keys(c.quick()).contains("fire"));
        QVERIFY(!keys(c.quick()).contains("surprised"));
        QVERIFY(changed.count() >= 1);
        for (int i = 0; i < 3; ++i) c.recordUse("fire");
        QCOMPARE(keys(c.quick()).first(), QString("fire"));
        // An emoji not in the list never counts.
        c.recordUse("myemoji;0-wus-d1-abc");
        QVERIFY(!keys(c.quick()).contains("myemoji;0-wus-d1-abc"));

        // Kept across a restart; three months later the old habit has faded below the defaults.
        EmojiCatalog again(settings(), [this] { return m_now; });
        QCOMPARE(keys(again.quick()).first(), QString("fire"));
        m_now += 120 * kDay;
        EmojiCatalog later(settings(), [this] { return m_now; });
        QCOMPARE(keys(later.quick()), (QStringList{"like", "heart", "laugh", "surprised"}));
    }

    void pointsFadeByHalfInThirtyDays()
    {
        EmojiUsage u;
        u.record("x", 0);
        u.record("x", 0);
        QCOMPARE(u.points("x", 0), 2.0);
        QVERIFY(qAbs(u.points("x", 30 * kDay) - 1.0) < 1e-9);
        QVERIFY(u.points("like", 0) > u.points("surprised", 0)); // the defaults keep Teams' order
        EmojiUsage back;
        back.load(u.save());
        QVERIFY(qAbs(back.points("x", 30 * kDay) - 1.0) < 1e-6);
    }
};

QTEST_GUILESS_MAIN(EmojiCatalogTest)
#include "tst_emojicatalog.moc"
