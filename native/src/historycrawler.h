#pragma once

#include "messagestore.h"

#include <QJsonArray>
#include <QObject>
#include <QString>
#include <QTimer>
#include <functional>

// "Keep full history": fetches every message of the conversations the user marked, slowly, into the
// MessageStore. One request at a time, at most one every 10 seconds, only while connected (active).
//
// For each marked conversation, in the order they were marked, the next request is the first of:
//   1. the newest page, when nothing is kept yet;
//   2. the next page of a gap (new messages came faster than a check could see) until it meets the
//      messages kept;
//   3. the page before the oldest kept message, until a short or empty page says that was the first;
// and every 5 minutes, before any of those, a look at the newest page of each marked conversation,
// to keep the stretch whole up to now. How far each conversation is kept (HistoryState) is in the
// store, so a restart goes on from there. A failed request (throttled, offline) waits 1, 2, 4 …
// minutes, at most 10, before the next.
class HistoryCrawler : public QObject
{
    Q_OBJECT
public:
    static constexpr int kPageSize = 25;
    static constexpr qint64 kIntervalMs = 10'000;
    static constexpr qint64 kCheckEveryMs = 5 * 60'000;
    static constexpr qint64 kFirstBackoffMs = 60'000;
    static constexpr qint64 kMaxBackoffMs = 10 * 60'000;
    static constexpr qint64 kRequestTimeoutMs = 2 * 60'000; // an answer that never came

    using Fetch = std::function<void(const QString &conversationId, qint64 beforeMs, int pageSize)>;
    using Save = std::function<void(const QString &conversationId, const QJsonArray &messages)>;
    using Clock = std::function<qint64()>;

    // fetch asks for a page (its answer comes back through pageArrived or pageFailed); save keeps a
    // page in the store; now is the time in ms (a test sets it).
    HistoryCrawler(Fetch fetch, Save save, Clock now = {}, QObject *parent = nullptr);

    // The store is replaced on signing out; nullptr stops the crawl.
    void setStore(MessageStore *store);
    // Connected and the conversation list loaded: requests may go out.
    void setActive(bool active);
    bool isActive() const { return m_active; }
    // The user marked or unmarked a conversation (the store keeps the mark).
    void setKeep(const QString &conversationId, bool keep);

    // Sends the next request, if one is due. The timer calls it every 10 seconds.
    void tick();
    void pageArrived(const QString &conversationId, qint64 beforeMs, const QJsonArray &messages);
    // The request out failed (throttled, offline): the next waits longer.
    void pageFailed();
    bool isWaiting() const { return !m_pending.conversationId.isEmpty(); }

    // "Keeping full history: back to 3 March 2024", "Full history kept"; empty when not kept.
    static QString statusText(const HistoryState &state, bool keep);

signals:
    // How far a conversation is kept has changed.
    void historyChanged(const QString &conversationId);

private:
    enum class Kind { Newest, Check, Gap, Back };
    struct Request {
        QString conversationId;
        qint64 before = 0;
        Kind kind = Kind::Newest;
        qint64 sentAt = 0;
    };
    bool nextRequest(Request &out) const;

    Fetch m_fetch;
    Save m_save;
    Clock m_now;
    MessageStore *m_store = nullptr;
    QTimer m_timer;
    bool m_active = false;
    Request m_pending;
    qint64 m_lastSentAt = 0;
    qint64 m_waitUntil = 0;
    int m_failures = 0;
};
