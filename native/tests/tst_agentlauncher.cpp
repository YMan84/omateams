// "Ask agent" (src/agentlauncher.cpp, agent-command-setting): the operator's command runs with no
// shell, in the home folder, with the open conversation in OMATEAMS_* variables; a command that
// cannot run is reported. A recording script stands in for the agent.
#include "agentlauncher.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class AgentLauncherTest : public QObject
{
    Q_OBJECT
    QTemporaryDir dir;
    QByteArray oldHome;

    QString script() const { return dir.filePath("record.sh"); }
    QString out() const { return dir.filePath("out.txt"); }

    // What the script recorded: its folder, its arguments, then the OMATEAMS_ variables, sorted.
    QStringList recorded() const
    {
        QFile file(out());
        if (!file.open(QIODevice::ReadOnly)) return {};
        return QString::fromUtf8(file.readAll()).split('\n', Qt::SkipEmptyParts);
    }

private slots:
    void initTestCase()
    {
        QVERIFY(dir.isValid());
        QFile file(script());
        QVERIFY(file.open(QIODevice::WriteOnly));
        // Writes beside, then moves, so the test never reads a half-written file.
        file.write("#!/bin/sh\n"
                   "out=\"$1\"; shift\n"
                   "{ pwd; for a in \"$@\"; do printf 'arg:%s\\n' \"$a\"; done; env | grep '^OMATEAMS_' | sort; } > \"$out.part\"\n"
                   "mv \"$out.part\" \"$out\"\n");
        file.close();
        QVERIFY(file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        // The home folder is the test's own, so ~/ and the working folder can be checked.
        oldHome = qgetenv("HOME");
        qputenv("HOME", dir.path().toUtf8());
    }

    void cleanupTestCase() { qputenv("HOME", oldHome); }

    void init() { QFile::remove(out()); }

    void theCommandGetsTheConversationInItsVariables()
    {
        // Left over from whatever started the app: never passed on when no thread is open.
        qputenv("OMATEAMS_THREAD_ID", "stale");
        const QString command = QStringLiteral("\"%1\" \"%2\" \"two words\" plain").arg(script(), out());
        QCOMPARE(Agent::start(command, {"19:abc@thread.v2", "Ada & Bob's \"chat\"", "", "/data/messages.db"}), QString());
        QTRY_VERIFY(QFile::exists(out()));
        QCOMPARE(recorded(), (QStringList{dir.path(), "arg:two words", "arg:plain", "OMATEAMS_CHAT_ID=19:abc@thread.v2",
                                          "OMATEAMS_CHAT_TITLE=Ada & Bob's \"chat\"", "OMATEAMS_DB=/data/messages.db"}));
        qunsetenv("OMATEAMS_THREAD_ID");
    }

    void anOpenThreadIsPassedToo()
    {
        const QString command = QStringLiteral("\"%1\" \"%2\"").arg(script(), out());
        QCOMPARE(Agent::start(command, {"19:general@thread.tacv2", "Team › General", "1700000000000", "/data/messages.db"}), QString());
        QTRY_VERIFY(QFile::exists(out()));
        QVERIFY(recorded().contains("OMATEAMS_THREAD_ID=1700000000000"));
    }

    void aLeadingTildeIsTheHomeFolder()
    {
        const QString command = QStringLiteral("~/record.sh \"%1\"").arg(out());
        QCOMPARE(Agent::start(command, {"19:abc@thread.v2", "Ada", "", "/data/messages.db"}), QString());
        QTRY_VERIFY(QFile::exists(out()));
        QCOMPARE(recorded().value(0), dir.path());
    }

    void aCommandThatCannotRunIsReported()
    {
        const QString missing = dir.filePath("no-such-agent");
        QCOMPARE(Agent::start(missing, {"19:abc@thread.v2", "Ada", "", "/data/messages.db"}),
                 QStringLiteral("The agent command could not be started: %1").arg(missing));
        QCOMPARE(Agent::start(QStringLiteral("   "), {"19:abc@thread.v2", "Ada", "", "/data/messages.db"}), QStringLiteral("No agent command is set"));
    }
};

QTEST_GUILESS_MAIN(AgentLauncherTest)
#include "tst_agentlauncher.moc"
