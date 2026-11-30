// The sign-in helper's session folder after the rename from Kollega (src/signinhelper.cpp):
// the Microsoft session the helper kept as kollega-signin is taken over as omateams-signin.
#include "signinhelper.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

namespace {
void writeFile(const QString &path, const QByteArray &content)
{
    QVERIFY(QDir().mkpath(QFileInfo(path).path()));
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(content);
}

QByteArray readFile(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
}

class SignInHelperTest : public QObject
{
    Q_OBJECT
private slots:
    void legacySessionIsMovedToTheNewName()
    {
        QTemporaryDir data;
        writeFile(data.filePath(QStringLiteral("kollega-signin/QtWebEngine/Default/Cookies")), "session");

        QVERIFY(SignInHelper::takeOverLegacySession(data.path()));

        QVERIFY(!QDir(data.filePath(QStringLiteral("kollega-signin"))).exists());
        QCOMPARE(readFile(data.filePath(QStringLiteral("omateams-signin/QtWebEngine/Default/Cookies"))), QByteArray("session"));
    }

    void existingNewSessionIsKeptAndTheLegacyOneLeftAlone()
    {
        QTemporaryDir data;
        writeFile(data.filePath(QStringLiteral("kollega-signin/QtWebEngine/Default/Cookies")), "old");
        writeFile(data.filePath(QStringLiteral("omateams-signin/QtWebEngine/Default/Cookies")), "new");

        QVERIFY(!SignInHelper::takeOverLegacySession(data.path()));

        QCOMPARE(readFile(data.filePath(QStringLiteral("omateams-signin/QtWebEngine/Default/Cookies"))), QByteArray("new"));
        QCOMPARE(readFile(data.filePath(QStringLiteral("kollega-signin/QtWebEngine/Default/Cookies"))), QByteArray("old"));
    }

    void nothingHappensWithoutALegacySession()
    {
        QTemporaryDir data;

        QVERIFY(!SignInHelper::takeOverLegacySession(data.path()));

        QVERIFY(!QDir(data.filePath(QStringLiteral("omateams-signin"))).exists());
    }
};

QTEST_GUILESS_MAIN(SignInHelperTest)
#include "tst_signinhelper.moc"
