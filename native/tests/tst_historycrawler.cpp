// "Keep full history" (src/historycrawler.cpp) against a fake conversation: every message is
// fetched back to the first, a restart goes on where it stopped, new messages are caught up (a gap
// filled page by page), a failed page waits longer each time, and nothing is asked while not
// connected or for a conversation that is not marked. The clock is the test's, so no test waits.
#include "historycrawler.h"

#include <QDateTime>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QSet>
#include <QTemporaryDir>
#include <QTimeZone>
#include <QtTest>

namespace {

struct FakeConversation {
    QVector<qint64> times; // oldest first

    void add(qint64 from, int count, qint64 step = 1000)
    {
        for (int i = 0; i < count; ++i) times << from + i * step;
    }
    // The service's answer: up to `size` messages at or before `before` (0: the newest), newest first.
    QJsonArray page(qint64 before, int size) const
    {
        QJsonArray out;
        for (int i = int(times.size()) - 1; i >= 0 && out.size() < size; --i) {
            if (before > 0 && times[i] > before) continue;
            QJsonObject o;
            o.insert("id", QString::number(times[i]));
            o.insert("composetime", QDateTime::fromMSecsSinceEpoch(times[i], QTimeZone::UTC).toString(Qt::ISODateWithMs));
            out.append(o);
        }
        return out;
    }
};

struct Asked {
    QString conversationId;
    qint64 before;
};

} // namespace

class HistoryCrawlerTest : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    std::unique_ptr<MessageStore> m_store;
    QHash<QString, FakeConversation> m_conversations;
    QHash<QString, QSet<qint64>> m_saved;
    QVector<Asked> m_asked;
    qint64 m_now = 0;
    std::unique_ptr<HistoryCrawler> m_crawler;

    void makeCrawler()
    {
        m_crawler = std::make_unique<HistoryCrawler>(
            [this](const QString &cid, qint64 before, int size) {
                QCOMPARE(size, HistoryCrawler::kPageSize);
                m_asked << Asked{cid, before};
            },
            [this](const QString &cid, const QJsonArray &arr) {
                for (const auto &v : arr) m_saved[cid].insert(v.toObject().value("id").toString().toLongLong());
            },
            [this] { return m_now; });
        m_crawler->setStore(m_store.get());
    }
    // Ten seconds on, then the answer to the request that went out.
    bool step()
    {
        m_now += HistoryCrawler::kIntervalMs;
        const qsizetype before = m_asked.size();
        m_crawler->tick();
        if (m_asked.size() == before) return false;
        const Asked a = m_asked.constLast();
        m_crawler->pageArrived(a.conversationId, a.before, m_conversations.value(a.conversationId).page(a.before, HistoryCrawler::kPageSize));
        return true;
    }
    int runUntilIdle(int limit = 1000)
    {
        int n = 0;
        while (n < limit && step()) ++n;
        return n;
    }
    QSet<qint64> all(const QString &cid) const
    {
        const QVector<qint64> &t = m_conversations.value(cid).times;
        return QSet<qint64>(t.cbegin(), t.cend());
    }

private slots:
    void init()
    {
        m_store = std::make_unique<MessageStore>(m_dir.filePath(QString::number(QRandomGenerator::global()->generate()) + ".db"));
        m_conversations.clear();
        m_saved.clear();
        m_asked.clear();
        m_now = QDateTime(QDate(2026, 11, 30), QTime(12, 0), QTimeZone::UTC).toMSecsSinceEpoch();
        makeCrawler();
    }

    void everyMessageIsFetchedBackToTheFirst()
    {
        m_conversations["19:a"].add(m_now - 10'000'000, 112);
        m_crawler->setActive(true);
        m_crawler->setKeep("19:a", true);
        QCOMPARE(m_asked.size(), 1); // marking starts at once
        m_crawler->pageArrived("19:a", 0, m_conversations["19:a"].page(0, HistoryCrawler::kPageSize));
        runUntilIdle();
        QCOMPARE(m_saved.value("19:a"), all("19:a"));
        const HistoryState s = m_store->history("19:a");
        QVERIFY(s.beginning);
        QCOMPARE(s.oldest, m_conversations["19:a"].times.first());
        QCOMPARE(HistoryCrawler::statusText(s, true), QString("Full history kept"));
        QCOMPARE(m_asked.size(), 5); // 112 messages in pages of 25 (the boundary message comes again in the next)
    }

    void anEmptyConversationIsKeptAtOnce()
    {
        m_conversations["19:empty"];
        m_crawler->setActive(true);
        m_crawler->setKeep("19:empty", true);
        m_crawler->pageArrived("19:empty", 0, {});
        QVERIFY(m_store->history("19:empty").beginning);
        QCOMPARE(runUntilIdle(), 0);
    }

    void aRestartGoesOnWhereItStopped()
    {
        m_conversations["19:a"].add(m_now - 10'000'000, 200);
        m_crawler->setActive(true);
        m_crawler->setKeep("19:a", true);
        m_crawler->pageArrived("19:a", 0, m_conversations["19:a"].page(0, HistoryCrawler::kPageSize));
        step();
        step();
        const qint64 reached = m_store->history("19:a").oldest;
        QVERIFY(!m_store->history("19:a").beginning);
        QCOMPARE(HistoryCrawler::statusText(m_store->history("19:a"), true),
                 "Keeping full history: back to " + QLocale(QLocale::English).toString(QDateTime::fromMSecsSinceEpoch(reached).date(), "d MMMM yyyy"));

        makeCrawler(); // OmaTeams started again
        m_crawler->setActive(true);
        QCOMPARE(m_asked.constLast().before, reached);
        m_crawler->pageArrived("19:a", reached, m_conversations["19:a"].page(reached, HistoryCrawler::kPageSize));
        runUntilIdle();
        QCOMPARE(m_saved.value("19:a"), all("19:a"));
    }

    void newMessagesAreCaughtUpEvenWhenMoreCameThanAPageHolds()
    {
        m_conversations["19:a"].add(m_now - 10'000'000, 30);
        m_crawler->setActive(true);
        m_crawler->setKeep("19:a", true);
        m_crawler->pageArrived("19:a", 0, m_conversations["19:a"].page(0, HistoryCrawler::kPageSize));
        runUntilIdle();
        QVERIFY(m_store->history("19:a").beginning);

        // Five minutes later: a few new messages, seen by the check.
        m_conversations["19:a"].add(m_now, 3);
        m_now += HistoryCrawler::kCheckEveryMs;
        runUntilIdle();
        QCOMPARE(m_saved.value("19:a"), all("19:a"));
        QCOMPARE(m_store->history("19:a").newest, m_conversations["19:a"].times.last());

        // Then 80 new ones between two checks: the gap between them is fetched page by page.
        m_conversations["19:a"].add(m_now + 1000, 80);
        m_now += HistoryCrawler::kCheckEveryMs;
        QVERIFY(step());
        QVERIFY(m_store->history("19:a").gapBefore > 0);
        QCOMPARE(HistoryCrawler::statusText(m_store->history("19:a"), true), QString("Keeping full history: catching up"));
        runUntilIdle();
        const HistoryState s = m_store->history("19:a");
        QCOMPARE(s.gapBefore, qint64(0));
        QCOMPARE(s.newest, m_conversations["19:a"].times.last());
        QCOMPARE(m_saved.value("19:a"), all("19:a"));
        QCOMPARE(HistoryCrawler::statusText(s, true), QString("Full history kept"));
    }

    void oneRequestAtATimeAtMostEveryTenSeconds()
    {
        m_conversations["19:a"].add(m_now - 10'000'000, 100);
        m_crawler->setActive(true);
        m_crawler->setKeep("19:a", true);
        m_crawler->tick();
        QCOMPARE(m_asked.size(), 1); // still waiting for the answer
        m_crawler->pageArrived("19:a", 0, m_conversations["19:a"].page(0, HistoryCrawler::kPageSize));
        m_now += HistoryCrawler::kIntervalMs - 1;
        m_crawler->tick();
        QCOMPARE(m_asked.size(), 1);
        m_now += 1;
        m_crawler->tick();
        QCOMPARE(m_asked.size(), 2);
    }

    void aFailedPageWaitsLongerEachTime()
    {
        m_conversations["19:a"].add(m_now - 10'000'000, 100);
        m_crawler->setActive(true);
        m_crawler->setKeep("19:a", true);
        for (qint64 wait : {1, 2, 4, 8, 10, 10}) {
            m_crawler->pageFailed(); // throttled, say
            m_now += wait * 60'000 - 1;
            const qsizetype asked = m_asked.size();
            m_crawler->tick();
            QCOMPARE(m_asked.size(), asked);
            m_now += 1;
            m_crawler->tick();
            QCOMPARE(m_asked.size(), asked + 1);
        }
        // An answer resets the wait.
        m_crawler->pageArrived("19:a", 0, m_conversations["19:a"].page(0, HistoryCrawler::kPageSize));
        m_now += HistoryCrawler::kIntervalMs;
        const qsizetype asked = m_asked.size();
        m_crawler->tick();
        QCOMPARE(m_asked.size(), asked + 1);
    }

    void anAnswerThatNeverCameIsAskedAgain()
    {
        m_conversations["19:a"].add(m_now - 10'000'000, 100);
        m_crawler->setActive(true);
        m_crawler->setKeep("19:a", true);
        m_now += HistoryCrawler::kRequestTimeoutMs;
        m_crawler->tick();
        QCOMPARE(m_asked.size(), 2);
        QCOMPARE(m_asked[1].before, qint64(0));
    }

    void nothingIsAskedWhileNotConnectedOrForAConversationNotMarked()
    {
        m_conversations["19:a"].add(m_now - 10'000'000, 100);
        m_crawler->setKeep("19:a", true);
        QCOMPARE(runUntilIdle(), 0); // not active
        m_crawler->setActive(true);
        QCOMPARE(m_asked.size(), 1);
        m_crawler->pageArrived("19:a", 0, m_conversations["19:a"].page(0, HistoryCrawler::kPageSize));
        m_crawler->setKeep("19:a", false);
        QCOMPARE(runUntilIdle(), 0);
        QVERIFY(m_store->history("19:a").newest > 0); // what was fetched stays
        QCOMPARE(HistoryCrawler::statusText(m_store->history("19:a"), false), QString());

        m_crawler->setKeep("19:a", true);
        m_crawler->setActive(false); // the answer to a request sent just before going offline
        const Asked last = m_asked.constLast();
        const HistoryState before = m_store->history("19:a");
        m_crawler->pageArrived(last.conversationId, last.before, m_conversations["19:a"].page(last.before, HistoryCrawler::kPageSize));
        QCOMPARE(m_store->history("19:a"), before);
    }

    void conversationsAreKeptOneAfterAnother()
    {
        m_conversations["19:a"].add(m_now - 10'000'000, 60);
        m_conversations["19:b"].add(m_now - 20'000'000, 60);
        m_crawler->setActive(true);
        m_crawler->setKeep("19:a", true);
        m_crawler->pageArrived("19:a", 0, m_conversations["19:a"].page(0, HistoryCrawler::kPageSize));
        m_crawler->setKeep("19:b", true);
        runUntilIdle();
        QCOMPARE(m_saved.value("19:a"), all("19:a"));
        QCOMPARE(m_saved.value("19:b"), all("19:b"));
        int switches = 0;
        for (int i = 1; i < m_asked.size(); ++i) switches += m_asked[i].conversationId != m_asked[i - 1].conversationId;
        QCOMPARE(switches, 1);
    }
};

QTEST_GUILESS_MAIN(HistoryCrawlerTest)
#include "tst_historycrawler.moc"
