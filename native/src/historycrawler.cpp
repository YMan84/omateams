#include "historycrawler.h"

#include <QDateTime>
#include <QJsonObject>
#include <QLocale>
#include <QLoggingCategory>
#include <algorithm>

Q_LOGGING_CATEGORY(lcCrawl, "omateams.history")

namespace {

// The earliest and latest time on a page, system events included (as ChatParser::parseMessages pages).
void pageTimes(const QJsonArray &messages, qint64 &oldest, qint64 &newest)
{
    oldest = newest = 0;
    for (const auto &v : messages) {
        const QJsonObject o = v.toObject();
        const QString time = o.value(QLatin1String("composetime")).toString(o.value(QLatin1String("originalarrivaltime")).toString());
        const qint64 t = QDateTime::fromString(time, Qt::ISODateWithMs).toMSecsSinceEpoch();
        if (t <= 0) continue;
        if (oldest == 0 || t < oldest) oldest = t;
        newest = std::max(newest, t);
    }
}

} // namespace

HistoryCrawler::HistoryCrawler(Fetch fetch, Save save, Clock now, QObject *parent)
    : QObject(parent), m_fetch(std::move(fetch)), m_save(std::move(save)), m_now(std::move(now))
{
    if (!m_now) m_now = [] { return QDateTime::currentMSecsSinceEpoch(); };
    m_timer.setInterval(int(kIntervalMs));
    connect(&m_timer, &QTimer::timeout, this, &HistoryCrawler::tick);
}

void HistoryCrawler::setStore(MessageStore *store)
{
    m_store = store;
    m_pending = {};
}

void HistoryCrawler::setActive(bool active)
{
    if (m_active == active) return;
    m_active = active;
    m_pending = {}; // an answer still on its way is kept, but no longer steers the crawl
    if (active) {
        m_failures = 0;
        m_waitUntil = 0;
        m_timer.start();
        tick();
    } else {
        m_timer.stop();
    }
}

void HistoryCrawler::setKeep(const QString &conversationId, bool keep)
{
    if (!m_store) return;
    m_store->setKeepFullHistory(conversationId, keep);
    emit historyChanged(conversationId);
    if (keep) tick(); // start now, unless a request went out less than 10 seconds ago
}

bool HistoryCrawler::nextRequest(Request &out) const
{
    const QStringList kept = m_store->keptConversations();
    const qint64 now = m_now();
    // A look at the newest messages of every conversation already started, every 5 minutes.
    for (const QString &id : kept) {
        const HistoryState s = m_store->history(id);
        if (s.newest > 0 && now - s.checkedAt >= kCheckEveryMs) {
            out = {id, 0, Kind::Check, now};
            return true;
        }
    }
    for (const QString &id : kept) {
        const HistoryState s = m_store->history(id);
        if (s.newest == 0) out = {id, 0, Kind::Newest, now};
        else if (s.gapBefore > 0) out = {id, s.gapBefore, Kind::Gap, now};
        else if (!s.beginning) out = {id, s.oldest, Kind::Back, now};
        else continue;
        return true;
    }
    return false;
}

void HistoryCrawler::tick()
{
    if (!m_active || !m_store || !m_store->isOpen()) return;
    const qint64 now = m_now();
    if (isWaiting()) {
        if (now - m_pending.sentAt < kRequestTimeoutMs) return;
        qCInfo(lcCrawl) << "no answer for" << m_pending.conversationId << "- asking again";
        m_pending = {};
    }
    if (now < m_waitUntil || (m_lastSentAt > 0 && now - m_lastSentAt < kIntervalMs)) return;
    Request r;
    if (!nextRequest(r)) return;
    m_pending = r;
    m_lastSentAt = now;
    m_fetch(r.conversationId, r.before, kPageSize);
}

void HistoryCrawler::pageArrived(const QString &conversationId, qint64 beforeMs, const QJsonArray &messages)
{
    if (m_save) m_save(conversationId, messages);
    if (!m_store || m_pending.conversationId != conversationId || m_pending.before != beforeMs) return;
    const Kind kind = m_pending.kind;
    const qint64 asked = m_pending.sentAt;
    m_pending = {};
    m_failures = 0;
    m_waitUntil = 0;

    qint64 oldest = 0, newest = 0;
    pageTimes(messages, oldest, newest);
    const bool full = messages.size() >= kPageSize && oldest > 0;
    HistoryState s = m_store->history(conversationId);
    switch (kind) {
    case Kind::Newest:
        s = {};
        s.checkedAt = asked;
        if (oldest == 0) { // nothing said yet: whole from the start up to now
            s.newest = s.oldest = asked;
            s.beginning = true;
        } else {
            s.newest = newest;
            s.oldest = oldest;
            s.beginning = !full;
        }
        break;
    case Kind::Check:
        s.checkedAt = asked;
        if (oldest == 0) break;
        if (s.gapBefore > 0) {
            // Already filling a gap: this page either meets its top or starts a new one above it.
            if (oldest <= s.gapTop || !full) s.gapTop = std::max(s.gapTop, newest);
            else { s.gapTop = newest; s.gapBefore = oldest; }
        } else if (oldest <= s.newest || !full) {
            s.newest = std::max(s.newest, newest);
        } else {
            s.gapTop = newest;
            s.gapBefore = oldest;
        }
        break;
    case Kind::Gap:
        if (!full || oldest <= s.newest || oldest >= s.gapBefore) {
            s.newest = std::max(s.newest, s.gapTop);
            s.gapBefore = s.gapTop = 0;
        } else {
            s.gapBefore = oldest;
        }
        break;
    case Kind::Back:
        if (oldest > 0 && oldest < s.oldest) s.oldest = oldest;
        // A short or empty page, or one that went no further back: that was the first message.
        if (!full || oldest >= beforeMs) s.beginning = true;
        break;
    }
    m_store->setHistory(conversationId, s);
    if (s.beginning && kind == Kind::Back) qCInfo(lcCrawl) << "full history kept for" << conversationId;
    emit historyChanged(conversationId);
}

void HistoryCrawler::pageFailed()
{
    if (!isWaiting()) return;
    const QString conversationId = m_pending.conversationId;
    m_pending = {};
    const qint64 wait = std::min(kMaxBackoffMs, kFirstBackoffMs << std::min(m_failures, 4));
    ++m_failures;
    m_waitUntil = m_now() + wait;
    qCInfo(lcCrawl) << "a page of" << conversationId << "failed; waiting" << wait / 1000 << "s";
}

QString HistoryCrawler::statusText(const HistoryState &s, bool keep)
{
    if (!keep) return {};
    if (s.newest > 0 && s.beginning && s.gapBefore == 0) return tr("Full history kept");
    if (s.oldest <= 0) return tr("Keeping full history: starting");
    if (s.beginning) return tr("Keeping full history: catching up");
    const QString date = QLocale(QLocale::English).toString(QDateTime::fromMSecsSinceEpoch(s.oldest).date(), QStringLiteral("d MMMM yyyy"));
    return tr("Keeping full history: back to %1").arg(date);
}
