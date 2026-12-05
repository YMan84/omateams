#pragma once

#include <QObject>
#include <QString>

#include <functional>

#include "notifications.h" // omawarp: Card, CardSender

struct ActivityItem;

// OmaTeams' desktop notifications, each a card sent through omawarp's sender (Omarchy's
// omarchy-notification-send; the framework's decisions/notifications-through-omarchy-helper.md):
// a new message or mention, an Activity entry, a finished download, a meeting reminder, the
// incoming call and, when it stopped ringing unanswered, the missed call. A click or a button starts
// OmaTeams again with a request (StartRequest), which the open window acts on: the shell runs the
// command, so it works after a shell restart. Text from Teams goes in a card's headline and body as
// it is (omawarp's sender escapes the body and keeps a leading "-" from being read as an option)
// and, for a command, only as a whole argument after OmaTeams' own words. `picture` is the person's
// cached photo, a local file, or empty. Whether a card is wanted at all (a muted chat, my own Do not disturb)
// is Backend's to decide; Omarchy's do-not-disturb is the sender's.
class Notifier : public QObject
{
    Q_OBJECT
public:
    // `program`: what a click or a button starts, OmaTeams itself.
    Notifier(CardSender *sender, const QString &program, QObject *parent = nullptr);

    void message(const QString &title, const QString &preview, const QString &chatId, bool mention, const QString &picture = {});
    void activity(const ActivityItem &item, const QString &picture = {});
    void download(const QString &path);
    // `minutes` before the meeting; Join and Open chat only where there is a link and a chat.
    void reminder(const QString &eventId, const QString &subject, const QString &startsAt, int minutes, bool canJoin, bool hasChat);
    // The incoming call: a card that stays, with Answer and Decline for this call (its id) only.
    void ringing(const QString &who, const QString &callId, const QString &picture = {});
    // It stopped ringing. Answered or declined here, the card goes; otherwise "Missed call" takes its
    // place, opening the chat with the caller when there is one.
    void stoppedRinging(bool handledHere, const QString &who, const QString &chatId);

    // How a card is taken away, by its headline (Omarchy's omarchy-notification-dismiss); the tests
    // replace it.
    std::function<void(const QString &headline)> dismiss;
    static QString ringingHeadline();

private:
    void endRinging();

    CardSender *m_sender;
    QString m_program;
    // The ringing card: its id once the shell gave it, whether it still rings, and how it ended.
    uint m_ringId = 0;
    int m_ring = 0;
    bool m_ringing = false;
    bool m_ended = false;
    bool m_handledHere = false;
    QString m_caller, m_callerChat, m_callerPicture;
};
