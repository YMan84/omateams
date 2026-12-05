#include "notifier.h"

#include <QFileInfo>
#include <QProcess>

#include <utility>

#include "models.h"

namespace {
// Nerd Font glyphs, as omawarp's Icons.js names them.
const QString kChat = QString(QChar(0xf27a));
const QString kMention = QString(QChar(0xf1fa));
const QString kCall = QString(QChar(0xf095));
const QString kDownload = QString(QChar(0xf019));
const QString kCalendar = QString(QChar(0xf073));
const QString kBell = QString(QChar(0xf0f3));
}

Notifier::Notifier(CardSender *sender, const QString &program, QObject *parent)
    : QObject(parent)
    , dismiss([](const QString &headline) { QProcess::startDetached(QStringLiteral("omarchy-notification-dismiss"), {headline}); })
    , m_sender(sender)
    , m_program(program)
{
}

QString Notifier::ringingHeadline()
{
    return tr("Incoming call");
}

void Notifier::message(const QString &title, const QString &preview, const QString &chatId, bool mention, const QString &picture)
{
    Card card;
    card.headline = title;
    card.body = preview;
    card.image = picture;
    card.glyph = mention ? kMention : kChat;
    card.sound = QStringLiteral("message-new-instant");
    card.exec = {m_program, QStringLiteral("--open-chat"), chatId};
    m_sender->send(card);
}

void Notifier::activity(const ActivityItem &item, const QString &picture)
{
    Card card;
    card.headline = item.who + QLatin1Char(' ') + item.text + (item.where.isEmpty() ? QString() : QStringLiteral(" · ") + item.where);
    card.body = item.preview;
    card.image = picture;
    card.glyph = kBell;
    card.sound = QStringLiteral("message-new-instant");
    card.exec = {m_program, QStringLiteral("--open-activity"), item.id};
    m_sender->send(card);
}

void Notifier::download(const QString &path)
{
    Card card;
    card.headline = tr("Download finished");
    card.body = QFileInfo(path).fileName();
    card.glyph = kDownload;
    card.sound = QStringLiteral("complete");
    card.actions = {{tr("Open"), {m_program, QStringLiteral("--open-download")}},
                    {tr("Show in folder"), {m_program, QStringLiteral("--show-download")}}};
    card.with = {path};
    m_sender->send(card);
}

void Notifier::reminder(const QString &eventId, const QString &subject, const QString &startsAt, int minutes, bool canJoin, bool hasChat)
{
    Card card;
    card.headline = tr("In %1 minutes: %2").arg(minutes).arg(subject.isEmpty() ? tr("meeting") : subject);
    card.body = tr("Starts at %1").arg(startsAt);
    card.glyph = kCalendar;
    card.sound = QStringLiteral("alarm-clock-elapsed");
    card.sticky = true;
    if (canJoin) card.actions.append({tr("Join"), {m_program, QStringLiteral("--join-meeting")}});
    if (hasChat) card.actions.append({tr("Open chat"), {m_program, QStringLiteral("--open-meeting-chat")}});
    if (!card.actions.isEmpty()) card.with = {eventId};
    m_sender->send(card);
}

void Notifier::ringing(const QString &who, const QString &callId, const QString &picture)
{
    m_ringId = 0;
    m_ringing = true;
    m_ended = false;
    m_callerPicture = picture;
    const int ring = ++m_ring;
    Card card;
    card.headline = ringingHeadline();
    card.body = tr("%1 is calling you").arg(who.isEmpty() ? tr("Someone") : who);
    card.image = picture;
    card.glyph = kCall;
    card.urgency = QStringLiteral("critical");
    card.sticky = true;
    // No sound: the call rings with OmaTeams' own ringtone while it lasts.
    card.actions = {{tr("Answer"), {m_program, QStringLiteral("--answer-call")}},
                    {tr("Decline"), {m_program, QStringLiteral("--decline-call")}}};
    card.with = {callId};
    m_sender->send(card, [this, ring](uint id) {
        if (ring != m_ring) return; // a later call rings now
        m_ringId = id;
        if (m_ended) endRinging(); // it stopped before the shell gave the card's id
    });
}

void Notifier::stoppedRinging(bool handledHere, const QString &who, const QString &chatId)
{
    if (!m_ringing) return;
    m_ringing = false;
    m_ended = true;
    m_handledHere = handledHere;
    m_caller = who;
    m_callerChat = chatId;
    if (m_ringId) endRinging();
}

void Notifier::endRinging()
{
    const uint id = std::exchange(m_ringId, 0);
    m_ended = false;
    if (m_handledHere) {
        dismiss(ringingHeadline());
        return;
    }
    Card card;
    card.headline = tr("Missed call");
    card.body = tr("%1 called you").arg(m_caller.isEmpty() ? tr("Someone") : m_caller);
    card.image = m_callerPicture;
    card.glyph = kCall;
    card.replaces = id;
    if (!m_callerChat.isEmpty()) card.exec = {m_program, QStringLiteral("--open-chat"), m_callerChat};
    m_sender->send(card);
}
