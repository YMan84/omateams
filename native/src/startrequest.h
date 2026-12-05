#pragma once

#include <QString>
#include <QStringList>

// What a start of omateams asks the window that is already open (omawarp's Instance carries it,
// one window per user): nothing, to show the window (Super+T, the menu), or {"open-chat", <id>}
// (`omateams --open-chat <id>`, the atom launcher's `ot`). The receiving side checks the request:
// anything else, or an id that is not a Teams conversation id, is ignored.
namespace StartRequest {

// The request this start's arguments make.
QStringList fromArguments(const QStringList &arguments);
// The chat a request opens, or "" when it opens none: a request to show, or one that is ignored.
QString chatToOpen(const QStringList &request);
// Whether the request is one this window acts on: empty (show) or a valid open-chat.
bool isUnderstood(const QStringList &request);
// A Teams conversation id: "19:" or "48:" and the like, then letters, digits and @ . _ : - only,
// at most 512 characters ("19:abc@thread.v2", "19:a_b@unq.gbl.spaces", "48:notes").
bool isConversationId(const QString &id);

}
