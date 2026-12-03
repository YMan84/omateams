// The emoji picker's list (src/emojicatalog.cpp): Teams' list loaded from the resources with
// reaction keys Teams shows, the grid by category, search by name and keywords with the best
// first, and the quick reactions learned from use (points that fade by half in 30 days, Teams'
// defaults with a head start), kept across a restart. The clock is the test's.
#include "emojicatalog.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QSignalSpy>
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
        QCOMPARE(keys(c.quick()), (QStringList{"like", "heart", "laugh", "surprised", "sad"}));
        QSignalSpy changed(&c, &EmojiCatalog::quickChanged);
        // One use of 🔥 does not push a default out yet; a few do, and it leads after enough.
        c.recordUse("fire");
        QCOMPARE(keys(c.quick()), (QStringList{"like", "heart", "laugh", "surprised", "sad"}));
        c.recordUse("fire");
        c.recordUse("fire");
        QVERIFY(keys(c.quick()).contains("fire"));
        QVERIFY(!keys(c.quick()).contains("sad"));
        QVERIFY(changed.count() >= 1);
        for (int i = 0; i < 3; ++i) c.recordUse("fire");
        QCOMPARE(keys(c.quick()).first(), QString("fire"));
        // A key that is neither in the list nor an organization's emoji never counts.
        c.recordUse("nonsense");
        QVERIFY(!keys(c.quick()).contains("nonsense"));

        // Kept across a restart; three months later the old habit has faded below the defaults.
        EmojiCatalog again(settings(), [this] { return m_now; });
        QCOMPARE(keys(again.quick()).first(), QString("fire"));
        m_now += 120 * kDay;
        EmojiCatalog later(settings(), [this] { return m_now; });
        QCOMPARE(keys(later.quick()), (QStringList{"like", "heart", "laugh", "surprised", "sad"}));
    }

    void theOrganizationsEmojiListIsReadNewestFirstWithoutTheDeleted()
    {
        // OST docs/spec/custom-emoji.md: {categories: [{emoticons: [...]}]}, id "name;documentId".
        QJsonArray emoticons;
        emoticons << QJsonObject{{"id", "party-parrot;0-wus-d1-aaa"}, {"documentId", "0-wus-d1-aaa"}, {"shortcuts", QJsonArray{"party-parrot"}},
                                 {"createdOn", 1700000000000.0}};
        emoticons << QJsonObject{{"id", "ship-it;0-wus-d1-bbb"}, {"shortcuts", QJsonArray{"ship-it"}}, {"createdOn", "1750000000000"}};
        emoticons << QJsonObject{{"id", "gone;0-wus-d1-ccc"}, {"shortcuts", QJsonArray{"gone"}}, {"isDeleted", true}};
        emoticons << QJsonObject{{"id", "no-document"}, {"shortcuts", QJsonArray{"no-document"}}};
        emoticons << QJsonObject{{"id", "party-parrot;0-wus-d1-aaa"}};
        const auto list = EmojiCatalog::parseCustomEmoji(QJsonObject{{"categories", QJsonArray{QJsonObject{{"id", "customEmoji"}, {"emoticons", emoticons}}}}});
        QCOMPARE(list.size(), 2);
        QCOMPARE(list[0].key, QString("ship-it;0-wus-d1-bbb")); // newest first
        QCOMPARE(list[0].name, QString("ship-it"));
        QCOMPARE(list[1].key, QString("party-parrot;0-wus-d1-aaa"));
        QVERIFY(EmojiCatalog::parseCustomEmoji(QJsonObject{}).isEmpty());
        QVERIFY(EmojiCatalog::isCustomKey("a;b"));
        QVERIFY(!EmojiCatalog::isCustomKey("like"));
        QVERIFY(!EmojiCatalog::isCustomKey(";b"));
        QVERIFY(!EmojiCatalog::isCustomKey("a;b;c"));
    }

    void theOrganizationsEmojiAreFoundOnlyForAReaction()
    {
        EmojiCatalog c(settings(), [this] { return m_now; });
        c.setCustomEmoji({{"party-parrot;0-wus-d1-aaa", "party-parrot", 2}, {"ship-it;0-wus-d1-bbb", "ship-it", 1}});
        // Not for the message box (they cannot be sent in text yet).
        c.setQuery("parrot");
        QVERIFY(!shownKeys(c, 50).contains("party-parrot;0-wus-d1-aaa"));
        // For a reaction: found by a word of the name, as a picture's key with its :name:.
        QSignalSpy grid(&c, &EmojiCatalog::queryChanged);
        c.setWithCustom(true);
        QVERIFY(grid.count() >= 1);
        // Scored like the rest: Teams' own Parrot (the exact name) first, then the org's by a word of its name.
        QCOMPARE(c.at(0).value("key").toString(), QString("1f99c_parrot"));
        QCOMPARE(c.at(1).value("key").toString(), QString("party-parrot;0-wus-d1-aaa"));
        QCOMPARE(c.at(1).value("emoji").toString(), QString(":party-parrot:"));
        QVERIFY(c.at(1).value("custom").toBool());
        c.setQuery("party-parrot");
        QCOMPARE(c.at(0).value("key").toString(), QString("party-parrot;0-wus-d1-aaa")); // its exact name
        c.setQuery("ship");
        QVERIFY(shownKeys(c, 50).contains("ship-it;0-wus-d1-bbb"));
        bool teamsOwn = false; // Teams' own ship too, mixed by score
        for (int i = 0; i < c.count(); ++i) teamsOwn |= !c.at(i).value("custom").toBool();
        QVERIFY(teamsOwn);
        c.setQuery("fire");
        QCOMPARE(c.at(0).value("custom").toBool(), false);
        // Browsing: a "Custom" category at the end.
        c.setQuery("");
        QCOMPARE(c.count(), c.size());
        QCOMPARE(c.at(c.count() - 1).value("custom").toBool(), true);
        c.setWithCustom(false);
        QCOMPARE(c.count(), c.size() - 2);
        // A new list replaces the old one.
        c.setCustomEmoji({{"ship-it;0-wus-d1-bbb", "ship-it", 1}});
        QCOMPARE(c.size() - c.count(), 1);
    }

    void anOrganizationsEmojiEarnsAQuickReactionSlot()
    {
        EmojiCatalog c(settings(), [this] { return m_now; });
        QCOMPARE(c.quick().size(), EmojiCatalog::kQuick);
        QCOMPARE(EmojiCatalog::kQuick, 5);
        const QString parrot = "party-parrot;0-wus-d1-aaa";
        for (int i = 0; i < 6; ++i) c.recordUse(parrot);
        // For a reaction it leads, drawn from its key alone (the org's list is not in yet).
        c.setWithCustom(true);
        QCOMPARE(keys(c.quick()).first(), parrot);
        QCOMPARE(c.quick().first().toMap().value("emoji").toString(), QString(":party-parrot:"));
        QVERIFY(c.quick().first().toMap().value("custom").toBool());
        QCOMPARE(c.quick().size(), EmojiCatalog::kQuick);
        // For the message box it gives its place to the next.
        c.setWithCustom(false);
        QVERIFY(!keys(c.quick()).contains(parrot));
        QCOMPARE(keys(c.quick()), (QStringList{"like", "heart", "laugh", "surprised", "sad"}));
        // Kept across a restart.
        EmojiCatalog again(settings(), [this] { return m_now; });
        again.setWithCustom(true);
        QCOMPARE(keys(again.quick()).first(), parrot);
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
