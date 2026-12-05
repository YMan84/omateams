#pragma once

#include <QString>
#include <QStringList>

// What a start of omateams asks the window that is already open (omawarp's Instance carries it,
// one window per user): nothing, to show the window (Super+T, the menu), or one request as
// {kind, value}, from `omateams --<kind> <value>`:
//   open-chat <conversation id>      the atom launcher's `ot`, a message's card, a missed call's
//   open-activity <entry id>         an Activity entry's card: its chat, at the message
//   answer-call, decline-call <id>   the incoming call's buttons, for that call only
//   open-download, show-download <path>   a finished download's buttons
//   join-meeting, open-meeting-chat <event id>   a meeting reminder's buttons
// The cards' commands put the value, which comes from Teams, after OmaTeams' own words (Notifier).
// The receiving side checks the request where it acts on it: anything else, or a value not of its
// kind's shape, is ignored.
namespace StartRequest {

// The request this start's arguments make: the first --<kind> with a value.
QStringList fromArguments(const QStringList &arguments);
// The request's value when it is {kind, a value of that kind's shape}, else "".
QString valueOf(const QStringList &request, const QString &kind);
// The chat a request opens, or "": valueOf(request, "open-chat").
QString chatToOpen(const QStringList &request);
// Whether the request is one this window acts on: empty (show) or one of the kinds above.
bool isUnderstood(const QStringList &request);
// A Teams conversation id: "19:" or "48:" and the like, then letters, digits and @ . _ : - only,
// at most 512 characters ("19:abc@thread.v2", "19:a_b@unq.gbl.spaces", "48:notes").
bool isConversationId(const QString &id);

}
