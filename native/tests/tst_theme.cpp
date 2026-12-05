// The Omarchy theme (src/theme.cpp): the palette read from colors.toml with fallbacks, light themes
// told apart, the text size from shell.toml, the colors a chat needs, and a theme switch followed
// live. Every test reads a theme folder of its own, never the desktop's.
#include "theme.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

namespace {
void writeTheme(const QString &dir, const QByteArray &colors, const QByteArray &shell = {})
{
    QVERIFY(QDir(dir).mkpath("theme"));
    QFile file(dir + "/theme/colors.toml");
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(colors);
    file.close();
    if (!shell.isEmpty()) {
        QFile size(dir + "/theme/shell.toml");
        QVERIFY(size.open(QIODevice::WriteOnly | QIODevice::Truncate));
        size.write(shell);
    }
}
}

class ThemeTest : public QObject
{
    Q_OBJECT
private slots:
    // --- from omaci ---------------------------------------------------------------------------

    void themeFallsBack()
    {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#FFD60A"));
        QCOMPARE(QColor(theme.accentForeground()), QColor(Qt::black)); // omawarp gives it as a color name
        QVERIFY(!theme.light());
    }

    void themeReadsAccent()
    {
        QTemporaryDir dir;
        writeTheme(dir.path(), "accent = \"#112233\"\n");
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#112233"));
        QCOMPARE(QColor(theme.accentForeground()), QColor(Qt::white));
    }

    void themeFollowsTheWholePaletteLightOnesToo()
    {
        QTemporaryDir dir;
        writeTheme(dir.path(), "mode = \"light\"\naccent = \"#1e66f5\"\nbackground = '#eff1f5'\nforeground = #4c4f69 # text\n"
                               "red = \"#d20f39\"\ngreen = \"#40a02b\"\n");
        Theme theme(dir.path());
        QVERIFY(theme.light());
        QCOMPARE(theme.background(), QString("#eff1f5"));
        QCOMPARE(theme.foreground(), QString("#4c4f69"));
        QCOMPARE(theme.bad(), QColor("#d20f39"));
        QCOMPARE(theme.ok(), QColor("#40a02b"));
        // What the theme leaves out keeps the app's own color.
        QCOMPARE(theme.warn(), QColor("#fbbf24"));
        // Surfaces sit between the background and the text.
        QVERIFY(theme.panel().lightnessF() < QColor("#eff1f5").lightnessF());
        QVERIFY(theme.panel().lightnessF() > theme.dim().lightnessF());
    }

    // --- OmaTeams' additions ------------------------------------------------------------------

    void theSidebarIsDarkerThanTheBackground()
    {
        // `chrome`, as Herdr's and omawarp's: the background 32% of the way to black on a dark theme
        // (Nord's #2e3440 gives Herdr's #1f232c), 5% on a light one.
        const auto near = [](const QColor &a, const QColor &b) {
            return qAbs(a.red() - b.red()) <= 1 && qAbs(a.green() - b.green()) <= 1 && qAbs(a.blue() - b.blue()) <= 1;
        };
        QTemporaryDir dark;
        writeTheme(dark.path(), "background = \"#2e3440\"\nforeground = \"#d8dee9\"\n");
        Theme nord(dark.path());
        QVERIFY(!nord.light());
        QVERIFY2(near(nord.chrome(), QColor("#1f232c")), qPrintable(nord.chrome().name()));
        QTemporaryDir light;
        writeTheme(light.path(), "mode = \"light\"\nbackground = \"#eff1f5\"\nforeground = \"#4c4f69\"\n");
        Theme latte(light.path());
        QVERIFY2(near(latte.chrome(), QColor("#e3e5e9")), qPrintable(latte.chrome().name()));
        // The shades of another surface: over() of the background are the background's own.
        QCOMPARE(nord.over(nord.backgroundColor(), .06), nord.hover());
        QCOMPARE(nord.over(nord.backgroundColor(), .085), nord.raised());
        QCOMPARE(nord.over(nord.backgroundColor(), .035), nord.panel());
    }

    void aBackgroundWithoutTextGetsTextThatReadsOnIt()
    {
        QTemporaryDir dir;
        writeTheme(dir.path(), "background = \"#fafafa\"\n");
        Theme theme(dir.path());
        QVERIFY(theme.light());
        QCOMPARE(theme.foreground(), QString("#1a1a1a"));
    }

    void sizesFollowTheShellTextSize()
    {
        QTemporaryDir small, large;
        writeTheme(small.path(), "", "[bar]\nbase-size = 30\n[font]\nbase-size = 12\n");
        writeTheme(large.path(), "", "[font]\nbase-size = 24\n");
        Theme a(small.path()), b(large.path());
        // 12 is the shell's default; the window's text is a little bigger, as in omaci.
        QCOMPARE(a.textSize(), 13);
        QCOMPARE(b.textSize(), 26);
        QVERIFY(b.spacing() > a.spacing());
        QVERIFY(b.avatarSize() > a.avatarSize());
        QVERIFY(a.smallTextSize() < a.textSize());
    }

    void bubblesStayRoundWhenTheWindowsAreSquare()
    {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.radius(), 0); // no Hyprland asked with a folder of its own
        QVERIFY(theme.bubbleRadius() > 0);
        theme.setRadius(8);
        QVERIFY(theme.bubbleRadius() > 8);
    }

    void presenceIsTeamsColorsWhateverTheTheme()
    {
        // A theme whose green is orange (as some Omarchy themes are) still shows available as green.
        QTemporaryDir dir;
        writeTheme(dir.path(), "green = \"#ff9f0a\"\nred = \"#ff5f4a\"\nyellow = \"#ffc27a\"\n");
        Theme theme(dir.path());
        QCOMPARE(theme.presenceColor("Available"), QColor("#6bb700"));
        QCOMPARE(theme.presenceColor("AvailableIdle"), QColor("#6bb700"));
        QCOMPARE(theme.presenceColor("DoNotDisturb"), QColor("#c4314b"));
        QCOMPARE(theme.presenceColor("InAConferenceCall"), QColor("#c4314b"));
        QCOMPARE(theme.presenceColor("BeRightBack"), QColor("#ffaa44"));
        QCOMPARE(theme.presenceColor("Offline"), theme.faint());
        QCOMPARE(theme.presenceColor(""), theme.faint());
    }

    void theDotsSymbolIsTeams()
    {
        // OST desktop/qml/PresenceBadge.qml: check, clock, bar, arrow, x; busy is a plain dot.
        QCOMPARE(Theme::presenceSymbol("Available"), QStringLiteral("presence-available"));
        QCOMPARE(Theme::presenceSymbol("AvailableIdle"), QStringLiteral("presence-available"));
        QCOMPARE(Theme::presenceSymbol("Away"), QStringLiteral("presence-away"));
        QCOMPARE(Theme::presenceSymbol("BeRightBack"), QStringLiteral("presence-away"));
        QCOMPARE(Theme::presenceSymbol("DoNotDisturb"), QStringLiteral("presence-dnd"));
        QCOMPARE(Theme::presenceSymbol("Presenting"), QStringLiteral("presence-dnd"));
        QCOMPARE(Theme::presenceSymbol("Focusing"), QStringLiteral("presence-dnd"));
        QCOMPARE(Theme::presenceSymbol("OutOfOffice"), QStringLiteral("presence-oof"));
        QCOMPARE(Theme::presenceSymbol("Offline"), QStringLiteral("presence-offline"));
        QVERIFY(Theme::presenceSymbol("Busy").isEmpty());
        QVERIFY(Theme::presenceSymbol("InACall").isEmpty());
        QVERIFY(Theme::presenceSymbol("Mystery").isEmpty());
        QVERIFY(Theme::presenceOutlined("Offline"));
        QVERIFY(Theme::presenceOutlined("OutOfOffice"));
        QVERIFY(!Theme::presenceOutlined("Available"));
        QVERIFY(!Theme::presenceOutlined("Busy"));
        // Focusing and the like are do not disturb: red.
        QTemporaryDir dir;
        writeTheme(dir.path(), "red = \"#aa0000\"\n");
        QCOMPARE(Theme(dir.path()).presenceColor("Focusing"), QColor("#c4314b"));
    }

    void aNameIsAlwaysTheSameColorAndReadsOnTheBackground()
    {
        QTemporaryDir dark, light;
        writeTheme(light.path(), "background = \"#ffffff\"\nforeground = \"#000000\"\n");
        Theme d(dark.path()), l(light.path());
        QCOMPARE(d.person("Ada Lovelace"), d.person("  ada lovelace "));
        QCOMPARE(Theme::hashHue("Ada Lovelace"), Theme::hashHue("ada lovelace"));
        QVERIFY(d.person("Ada Lovelace").lightnessF() > l.person("Ada Lovelace").lightnessF());
    }

    void myBubblesAreATintOfTheAccent()
    {
        QTemporaryDir dir;
        writeTheme(dir.path(), "background = \"#000000\"\nforeground = \"#ffffff\"\naccent = \"#0000ff\"\n");
        Theme theme(dir.path());
        QVERIFY(theme.mineBubble().blueF() > 0 && theme.mineBubble().blueF() < .5);
        QCOMPARE(theme.mineBubble().redF(), 0.0);
        QVERIFY(theme.otherBubble() != theme.mineBubble());
    }

    void aThemeSwitchIsFollowedLive()
    {
        QTemporaryDir dir;
        writeTheme(dir.path(), "background = \"#101010\"\naccent = \"#ff0000\"\n");
        Theme theme(dir.path());
        QSignalSpy changed(&theme, &Theme::changed);
        QVERIFY(!theme.light());

        writeTheme(dir.path(), "background = \"#f0f0f0\"\naccent = \"#00ff00\"\n");

        QTRY_VERIFY_WITH_TIMEOUT(theme.light(), 5000);
        QCOMPARE(theme.accent(), QString("#00ff00"));
        QVERIFY(changed.count() >= 1);
    }

    void aThemeFolderReplacedWholeIsFollowedToo()
    {
        // Omarchy switches themes by replacing the folder (a new symlink), not by editing the file.
        QTemporaryDir dir;
        writeTheme(dir.path(), "accent = \"#ff0000\"\n");
        Theme theme(dir.path());
        QVERIFY(QDir(dir.path() + "/theme").removeRecursively());
        writeTheme(dir.path(), "accent = \"#0000ff\"\n");
        QTRY_COMPARE_WITH_TIMEOUT(theme.accent(), QString("#0000ff"), 5000);
    }
};

QTEST_MAIN(ThemeTest) // omawarp's theme measures the font's cell: a GUI application
#include "tst_theme.moc"
