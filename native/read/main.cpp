// omateams-read: the conversations OmaTeams keeps, read from its message database without the app
// (read-only-reader-command). Made for agents: "Ask agent" points them here, and so does the
// operator's skill. It only reads: SQLite opens the database read-only, beside the running app.
#include "chatreader.h"
#include "chatrows.h"
#include "messagestore.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <cstdio>

namespace {
const char kUsage[] = R"(omateams-read - read the Teams conversations OmaTeams keeps (it never sends anything)

Usage: omateams-read <command> [options]

  chats [words]                 the conversations: title, kind, messages kept, newest, id
  last <chat> [N]               its N newest messages, oldest first (default 10)
  threads <chat> [N]            a channel's N threads of the newest activity (default 10)
  thread <chat> ['#post']       a channel post and its replies (default: the newest activity);
                                quote '#post' or give the bare id, or the shell drops it
  search <words> [--in <chat>] [-n N]
                                messages holding every word, in one conversation or all
                                (default 20; words of 3 letters or more match inside words)

<chat> is a conversation id, or words of its title ("Sean", "devops"). When several match, the
one whose title is the words wins, then the only one-to-one chat (for last and search) or the only
channel (for threads and thread); otherwise the matches are listed and the status is 2.
In a channel, #<id> is a post and "↳ #<id>" a reply in that post's thread.
Times are local. Only messages OmaTeams has fetched are kept: Keep full history, in a chat's ⋮ menu,
fetches the rest.

Options: --json (one JSON object), -h --help.
Database: ~/.local/share/omateams/omateams/messages.db; titles: ~/.cache/omateams/omateams/state/chats.tsv.
)";

void print(const QString &text, FILE *to = stdout)
{
    const QByteArray bytes = text.toUtf8();
    std::fwrite(bytes.constData(), 1, size_t(bytes.size()), to);
}

int usage(const QString &problem)
{
    print(QStringLiteral("omateams-read: %1\n\n").arg(problem) + QString::fromUtf8(kUsage), stderr);
    return 64;
}

// A trailing number is a count: "last Sean Daigneault 5".
int takeCount(QStringList &args, int fallback)
{
    bool ok = false;
    const int n = args.size() > 1 ? args.last().toInt(&ok) : 0;
    if (!ok || n <= 0) return fallback;
    args.removeLast();
    return n;
}
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    // The app's names, so the paths are the app's (main.cpp).
    QCoreApplication::setOrganizationName(QStringLiteral("omateams"));
    QCoreApplication::setApplicationName(QStringLiteral("omateams"));
    QLoggingCategory::setFilterRules(QStringLiteral("*.debug=false"));

    QStringList args = app.arguments().mid(1);
    if (args.isEmpty() || args.contains(QStringLiteral("-h")) || args.contains(QStringLiteral("--help"))) {
        print(QString::fromUtf8(kUsage));
        return args.isEmpty() ? 64 : 0;
    }
    const bool json = args.removeAll(QStringLiteral("--json")) > 0;
    const QString command = args.takeFirst();

    QString in;
    int count = -1;
    if (command == QLatin1String("search")) {
        for (int i = 0; i < args.size();) {
            if ((args[i] == QLatin1String("--in") || args[i] == QLatin1String("-n")) && i + 1 < args.size()) {
                if (args[i] == QLatin1String("--in")) in = args[i + 1];
                else count = args[i + 1].toInt();
                args.remove(i, 2);
            } else {
                ++i;
            }
        }
    }

    const QString database = MessageStore::defaultPath();
    MessageStore store(database, MessageStore::Access::ReadOnly);
    if (!store.isOpen()) {
        print(QFileInfo::exists(database) ? QStringLiteral("omateams-read: cannot read %1 (see above)\n").arg(database)
                                          : QStringLiteral("omateams-read: no message database at %1: OmaTeams makes it once signed in\n").arg(database),
              stderr);
        return 1;
    }
    const ChatReader reader(store, chatRowsPath());

    ChatReader::Output out;
    if (command == QLatin1String("chats")) {
        out = reader.chats(args.join(QLatin1Char(' ')), json);
    } else if (command == QLatin1String("last")) {
        count = takeCount(args, 10);
        if (args.isEmpty()) return usage(QStringLiteral("last needs a chat"));
        out = reader.last(args.join(QLatin1Char(' ')), count, json);
    } else if (command == QLatin1String("threads")) {
        count = takeCount(args, 10);
        if (args.isEmpty()) return usage(QStringLiteral("threads needs a chat"));
        out = reader.threads(args.join(QLatin1Char(' ')), count, json);
    } else if (command == QLatin1String("thread")) {
        QString post;
        // '#1796324823589', or the bare id (an unquoted # starts a shell comment): post ids are times in ms.
        static const QRegularExpression bareId(QStringLiteral("^\\d{10,}$"));
        if (args.size() > 1 && (args.last().startsWith(QLatin1Char('#')) || bareId.match(args.last()).hasMatch())) post = args.takeLast();
        if (args.isEmpty()) return usage(QStringLiteral("thread needs a chat"));
        out = reader.thread(args.join(QLatin1Char(' ')), post, json);
    } else if (command == QLatin1String("search")) {
        if (args.isEmpty()) return usage(QStringLiteral("search needs words"));
        out = reader.search(args.join(QLatin1Char(' ')), in, count > 0 ? count : 20, json);
    } else {
        return usage(QStringLiteral("unknown command: %1").arg(command));
    }
    print(out.text, out.status == 0 ? stdout : stderr);
    return out.status;
}
