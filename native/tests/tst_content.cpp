// Teams message content: HTML to text, links, files, reactions (src/content.cpp).
#include "content.h"

#include <QJsonDocument>
#include <QtTest>

using namespace Content;

class ContentTest : public QObject
{
    Q_OBJECT
private slots:
    void htmlToTextDecodesEntitiesAndDropsTags()
    {
        QCOMPARE(htmlToText(QStringLiteral("<p>Hello &amp; <b>bye</b></p>")), QStringLiteral("Hello & bye"));
        QCOMPARE(htmlToText(QStringLiteral("  <div>a<br>b</div>  ")), QStringLiteral("a\nb"));
    }

    void textToHtmlEscapesAndKeepsLineBreaks()
    {
        QCOMPARE(textToHtml(QStringLiteral("a <b>\nc ")), QStringLiteral("<p>a &lt;b&gt;<br>c</p>"));
    }

    // --- @mentions, as Teams sends them (OST docs/spec/messages-and-composer.md) ------------

    static QString mentionSpan(int itemid, const QString &nameHtml)
    {
        return QStringLiteral("<span itemtype=\"http:/" "/schema.skype.com/Mention\" itemscope=\"\" itemid=\"%1\">%2</span>").arg(itemid).arg(nameHtml);
    }
    static QVariantMap person(const QString &mri, const QString &name) { return {{"mri", mri}, {"name", name}}; }

    void aMentionIsTeamsMentionSpanAndEntry()
    {
        QJsonArray list;
        const QString html = textToHtmlWithMentions("hi @Bob Smith", {person("8:orgid:bob", "Bob Smith")}, &list);
        QCOMPARE(html, "<p>hi " + mentionSpan(0, "Bob Smith") + "</p>");
        QCOMPARE(list.size(), 1);
        const QJsonObject entry = list[0].toObject();
        QCOMPARE(entry.value("@type").toString(), QStringLiteral("http:/" "/schema.skype.com/Mention"));
        QCOMPARE(entry.value("itemid").toInt(-1), 0);
        QCOMPARE(entry.value("mri").toString(), QStringLiteral("8:orgid:bob"));
        QCOMPARE(entry.value("mentionType").toString(), QStringLiteral("person"));
        QCOMPARE(entry.value("displayName").toString(), QStringLiteral("Bob Smith"));
        QCOMPARE(entry.keys().size(), 5);
    }

    void aMessageWithMentionsKeepsItsMarkdown()
    {
        QJsonArray list;
        const QString typed = "**hey** @Bob Smith\n- ask @Ann Lee\n- then *done*";
        const QString html = textToHtmlWithMentions(typed, {person("8:orgid:bob", "Bob Smith"), person("8:orgid:ann", "Ann Lee")}, &list);
        QString expected = textToHtml("**hey** NAMEA\n- ask NAMEB\n- then *done*");
        expected.replace("NAMEA", mentionSpan(0, "Bob Smith")).replace("NAMEB", mentionSpan(1, "Ann Lee"));
        QCOMPARE(html, expected);
        QVERIFY(html.contains("<ul>"));
        QCOMPARE(list.size(), 2);
        QCOMPARE(list[1].toObject().value("mri").toString(), QStringLiteral("8:orgid:ann")); // itemids follow the text
        QCOMPARE(list[1].toObject().value("itemid").toInt(), 1);
    }

    void eachMentionOfAPersonIsItsOwnSpan()
    {
        QJsonArray list;
        const QString html = textToHtmlWithMentions("@Bob and @Bob", {person("8:orgid:bob", "Bob")}, &list);
        QCOMPARE(html, "<p>" + mentionSpan(0, "Bob") + " and " + mentionSpan(1, "Bob") + "</p>");
        QCOMPARE(list.size(), 2);
    }

    void theLongerNameWinsWhereTwoOverlap()
    {
        QJsonArray list;
        const QString html = textToHtmlWithMentions("@Bob Smith", {person("8:orgid:b", "Bob"), person("8:orgid:bs", "Bob Smith")}, &list);
        QCOMPARE(html, "<p>" + mentionSpan(0, "Bob Smith") + "</p>");
        QCOMPARE(list.size(), 1);
        QCOMPARE(list[0].toObject().value("mri").toString(), QStringLiteral("8:orgid:bs"));
    }

    void aNameIsEscapedInTheHtmlButNotInTheEntry()
    {
        QJsonArray list;
        const QString html = textToHtmlWithMentions("@Tom & <Jerry>", {person("8:orgid:t", "Tom & <Jerry>")}, &list);
        QCOMPARE(html, "<p>" + mentionSpan(0, "Tom &amp; &lt;Jerry&gt;") + "</p>");
        QCOMPARE(list[0].toObject().value("displayName").toString(), QStringLiteral("Tom & <Jerry>"));
    }

    void aNameInsideCodeIsNoMention()
    {
        QJsonArray list;
        const QString inlineCode = textToHtmlWithMentions("see `@Bob` and @Bob", {person("8:orgid:bob", "Bob")}, &list);
        QCOMPARE(inlineCode, textToHtml("see `@Bob` and NAME").replace("NAME", mentionSpan(0, "Bob")));
        QCOMPARE(list.size(), 1);
        QJsonArray none;
        const QString block = textToHtmlWithMentions("```\nping @Bob\n```", {person("8:orgid:bob", "Bob")}, &none);
        QVERIFY(block.contains("<code>ping @Bob</code>")); // a code block has a new id each time: compared by its code
        QVERIFY(!block.contains("schema.skype.com/Mention"));
        QVERIFY(none.isEmpty());
    }

    void aPickedPersonNoLongerInTheTextIsNoMention()
    {
        QJsonArray list;
        QCOMPARE(textToHtmlWithMentions("hello there", {person("8:orgid:bob", "Bob")}, &list), textToHtml("hello there"));
        QVERIFY(list.isEmpty());
        QCOMPARE(textToHtmlWithMentions("hi @Bob", {}, &list), textToHtml("hi @Bob"));
    }

    void parseContentSwapsTeamsEmojiForTheirAlt()
    {
        const ParsedContent p = parseContent(QStringLiteral(
            "<p>Hi <img itemtype=\"http://schema.skype.com/Emoji\" alt=\"😀\" src=\"https://statics.teams.cdn.office.net/x.png\"> there</p>"));
        QCOMPARE(p.text, QStringLiteral("Hi 😀 there"));
        QVERIFY(p.images.isEmpty());
        QVERIFY(!p.richText.contains(QLatin1String("<img")));
    }

    void parseContentTakesTheQuotedReplyOutOfTheMessage()
    {
        // Teams' reply: the quoted message (author, its id which is its time, a preview) before the answer.
        const ParsedContent p = parseContent(QStringLiteral(
            "<blockquote itemscope=\"\" itemtype=\"http://schema.skype.com/Reply\" itemid=\"1764531780000\">"
            "<strong itemprop=\"mri\" itemid=\"8:orgid:sean\">Sean Daigneault</strong>"
            "<span itemprop=\"time\" itemid=\"1764531780000\"></span>"
            "<p itemprop=\"preview\">dang, first code push &amp; it worked</p></blockquote>"
            "<p>hahahha, you pushed straight to the live instance?</p>"));
        QCOMPARE(p.quoteFrom, QStringLiteral("Sean Daigneault"));
        QCOMPARE(p.quoteText, QStringLiteral("dang, first code push & it worked"));
        QCOMPARE(p.quoteTime, qint64(1764531780000));
        // The answer alone: its text, its rich text, and so its preview and "Copy text".
        QCOMPARE(p.text, QStringLiteral("hahahha, you pushed straight to the live instance?"));
        QVERIFY2(!p.richText.contains(QStringLiteral("dang")), qPrintable(p.richText));
    }
    void parseContentLeavesAnOrdinaryQuoteInPlace()
    {
        const ParsedContent p = parseContent(QStringLiteral("<blockquote>quoted</blockquote><p>after</p>"));
        QVERIFY(p.quoteFrom.isEmpty());
        QVERIFY(p.richText.contains(QStringLiteral("quoted")));
    }

    void anOrganizationsEmojiStaysInTheTextNotAPicture()
    {
        // As Teams sends it (OST docs/spec/custom-emoji.md): an <img> of type CustomEmoji whose itemid is its key.
        const ParsedContent p = parseContent(QStringLiteral(
            "<p>Now that's what I call a project spec sheet <span contenteditable=\"false\"><img alt=\"kazu_the_legend\" "
            "itemid=\"kazu_the_legend;0-eus-d1-ab12\" itemtype=\"http://schema.skype.com/CustomEmoji\" "
            "src=\"https:&#47;&#47;us-prod.asyncgw.teams.microsoft.com&#47;v1&#47;objects&#47;0-eus-d1-ab12&#47;views&#47;imgt2_anim\" "
            "style=\"width:20px;height:20px;\"></span></p>"));
        QVERIFY(p.images.isEmpty()); // not a picture under the text
        QCOMPARE(p.text, QStringLiteral("Now that's what I call a project spec sheet :kazu_the_legend:"));
        // In the rich text, at its place, its name between markers the bubble swaps for the picture.
        QVERIFY2(p.richText.contains(QStringLiteral("sheet <!--emoji:kazu_the_legend;0-eus-d1-ab12-->:kazu_the_legend:<!--/emoji-->")),
                 qPrintable(p.richText));
    }

    void anOrganizationsEmojiPictureIsOnTheMediaGateway()
    {
        const QString gateway = QStringLiteral("https://us-prod.asyncgw.teams.microsoft.com");
        QCOMPARE(customEmojiPicture(gateway, QStringLiteral("cool-dodge;0-eus-d20-10c645b0")),
                 gateway + QStringLiteral("/v1/objects/0-eus-d20-10c645b0/views/imgt2"));
        // Its animated version (a GIF for an animated emoji, the same picture otherwise).
        QCOMPARE(customEmojiPicture(gateway, QStringLiteral("dance-rs;0-eus-d16-905cbb8c"), true),
                 gateway + QStringLiteral("/v1/objects/0-eus-d16-905cbb8c/views/imgt2_anim"));
        // Teams' own and Unicode emoji have no picture there; nor has anything without a gateway.
        QVERIFY(customEmojiPicture(gateway, QStringLiteral("like")).isEmpty());
        QVERIFY(customEmojiPicture(gateway, QStringLiteral("1f602_facewithtearsofjoy")).isEmpty());
        QVERIFY(customEmojiPicture(QString(), QStringLiteral("cool-dodge;0-eus-d20-10c645b0")).isEmpty());
        QVERIFY(customEmojiPicture(gateway, QStringLiteral("bad;id/with/slashes")).isEmpty());
    }

    void parseContentListsPictures()
    {
        const ParsedContent p = parseContent(QStringLiteral(
            "<p>look</p><img src=\"https://eu-api.asm.skype.com/v1/objects/0-abc/views/imgo?a=1&amp;b=2\" alt=\"\">"));
        QCOMPARE(p.text, QStringLiteral("look"));
        QCOMPARE(p.images, QStringList{QStringLiteral("https://eu-api.asm.skype.com/v1/objects/0-abc/views/imgo?a=1&b=2")});
    }

    void parseContentKeepsLabelledLinks()
    {
        const ParsedContent p = parseContent(QStringLiteral(
            "<p>see <a href=\"https://example.com/issues/3039?a=1&amp;b=2\">issue 3039</a></p>"));
        QCOMPARE(p.text, QStringLiteral("see issue 3039"));
        QVERIFY(p.richText.contains(QLatin1String("<a href=\"https://example.com/issues/3039?a=1&amp;b=2\">issue 3039</a>")));
    }

    void parseContentRefusesNonWebLinks()
    {
        const ParsedContent p = parseContent(QStringLiteral("<p><a href=\"javascript:alert(1)\">click</a></p>"));
        QCOMPARE(p.text, QStringLiteral("click"));
        QVERIFY(!p.richText.contains(QLatin1String("javascript")));
        QVERIFY(p.richText.contains(QLatin1String("<a>click</a>")));
    }

    void parseContentWithoutMarkupPassesTextThrough()
    {
        // Teams wraps every address in <a> in rich bodies; bare "Text" messages go through linkify().
        const ParsedContent p = parseContent(QStringLiteral("go to https://example.com now"));
        QCOMPARE(p.text, QStringLiteral("go to https://example.com now"));
        QCOMPARE(p.richText, p.text);
        QVERIFY(p.images.isEmpty());
    }

    void sanitizeNestedMentionInsideFormatting()
    {
        QCOMPARE(sanitizeTeamsHtml(QStringLiteral("<i>cc <span itemtype=\"http://schema.skype.com/Mention\" itemid=\"0\">Eve</span></i> <span>plain</span>")),
                 QStringLiteral("<i>cc <b>Eve</b></i> plain"));
    }

    void sanitizeKeepsFormattingDropsUnknownTags()
    {
        QCOMPARE(sanitizeTeamsHtml(QStringLiteral("<div><b>bold</b> <script>bad()</script> <font color=\"red\">red</font></div>")),
                 QStringLiteral("<div><b>bold</b> bad() red</div>"));
    }

    void sanitizeTurnsMentionsIntoBoldAndClosesThem()
    {
        QCOMPARE(sanitizeTeamsHtml(QStringLiteral(
                     "<p>Hi <span itemscope=\"\" itemtype=\"http://schema.skype.com/Mention\" itemid=\"0\">Andrea</span> and <at id=\"1\">Bob</at> ok</p>")),
                 QStringLiteral("<p>Hi <b>Andrea</b> and <b>Bob</b> ok</p>"));
    }

    void sanitizeKeepsOnlyWebAndMailLinks()
    {
        QCOMPARE(sanitizeTeamsHtml(QStringLiteral("<a href=\"mailto:a@b.c\">mail</a> <a href=\"file:///etc/passwd\">no</a>")),
                 QStringLiteral("<a href=\"mailto:a@b.c\">mail</a> <a>no</a>"));
    }

    // --- what the user types: Markdown -----------------------------------------------------------

    void markdownInlineFormatting_data()
    {
        QTest::addColumn<QString>("typed");
        QTest::addColumn<QString>("html");
        QTest::newRow("bold") << "say **hello** now" << "<p>say <b>hello</b> now</p>";
        QTest::newRow("italic with stars") << "say *hello* now" << "<p>say <i>hello</i> now</p>";
        QTest::newRow("italic with underscores") << "say _hello_ now" << "<p>say <i>hello</i> now</p>";
        QTest::newRow("strike") << "~~gone~~" << "<p><s>gone</s></p>";
        QTest::newRow("code") << "run `ls -la` here" << "<p>run <code>ls -la</code> here</p>";
        QTest::newRow("bold and italic together") << "***both***" << "<p><b><i>both</i></b></p>";
        QTest::newRow("italic inside bold") << "**a *b* c**" << "<p><b>a <i>b</i> c</b></p>";
        QTest::newRow("several on one line") << "**a** and ~~b~~ and `c`" << "<p><b>a</b> and <s>b</s> and <code>c</code></p>";
        QTest::newRow("markers inside code are not formatting") << "`a*b*c` and `**x**`" << "<p><code>a*b*c</code> and <code>**x**</code></p>";
        QTest::newRow("markup in code is escaped") << "`<div>&`" << "<p><code>&lt;div&gt;&amp;</code></p>";
        QTest::newRow("markup around bold is escaped") << "**<b>x</b>**" << "<p><b>&lt;b&gt;x&lt;/b&gt;</b></p>";
    }
    void markdownInlineFormatting()
    {
        QFETCH(QString, typed);
        QFETCH(QString, html);
        QCOMPARE(textToHtml(typed), html);
    }

    void thingsThatLookLikeMarkersButAreNot_data()
    {
        QTest::addColumn<QString>("typed");
        QTest::newRow("a product") << "2 * 3 * 4 = 24";
        QTest::newRow("stars inside words") << "5*3 and 2*4";
        QTest::newRow("snake case") << "use my_variable_name here";
        QTest::newRow("a path with underscores") << "see /srv/example/a_b_c/d_e_f";
        QTest::newRow("markers with spaces inside") << "** not bold ** and * not italic *";
        QTest::newRow("a single marker") << "a * b and c_ and ~ d";
        QTest::newRow("an empty pair") << "**** and ``";
    }
    void thingsThatLookLikeMarkersButAreNot()
    {
        QFETCH(QString, typed);
        const QString html = textToHtml(typed);
        QVERIFY2(!html.contains("<b>") && !html.contains("<i>") && !html.contains("<s>") && !html.contains("<code>"), qPrintable(html));
        QCOMPARE(html, "<p>" + typed.toHtmlEscaped() + "</p>");
    }

    void markersThatCrossAreLeftAsTyped()
    {
        QCOMPARE(textToHtml("**a *b** c*"), QStringLiteral("<p>**a *b** c*</p>"));
    }

    void bulletedAndNumberedLists()
    {
        QCOMPARE(textToHtml("- one\n- two\n- **three**"), QStringLiteral("<ul><li>one</li><li>two</li><li><b>three</b></li></ul>"));
        QCOMPARE(textToHtml("* one\n* two"), QStringLiteral("<ul><li>one</li><li>two</li></ul>"));
        QCOMPARE(textToHtml("1. one\n2. two\n10) ten"), QStringLiteral("<ol><li>one</li><li>two</li><li>ten</li></ol>"));
    }

    void aListBetweenParagraphs()
    {
        QCOMPARE(textToHtml("intro\n- a\n- b\noutro"), QStringLiteral("<p>intro</p><ul><li>a</li><li>b</li></ul><p>outro</p>"));
        QCOMPARE(textToHtml("- a\n\n- b"), QStringLiteral("<ul><li>a</li></ul><ul><li>b</li></ul>")); // an empty line ends a list
    }

    void aDashIsNotAListWithoutASpaceAndText()
    {
        QCOMPARE(textToHtml("-no list"), QStringLiteral("<p>-no list</p>"));
        QCOMPARE(textToHtml("- "), QStringLiteral("<p>-</p>")); // trimmed: a lone dash
        QCOMPARE(textToHtml("*word* is italic"), QStringLiteral("<p><i>word</i> is italic</p>")); // not a bullet
    }

    void quotes()
    {
        QCOMPARE(textToHtml("> first\n> **second**"), QStringLiteral("<blockquote>first<br><b>second</b></blockquote>"));
        QCOMPARE(textToHtml("before\n> quoted\nafter"), QStringLiteral("<p>before</p><blockquote>quoted</blockquote><p>after</p>"));
        QCOMPARE(textToHtml("a > b"), QStringLiteral("<p>a &gt; b</p>")); // only at the start of a line
    }

    void codeBlocks()
    {
        // Teams' own code block: an empty CodeBlockEditor paragraph, then <pre class="language-…"
        // itemid> with the code, tied by one id (OST docs/spec/message-types.md).
        static const QRegularExpression block(QStringLiteral(
            "^<p itemtype=\"http://schema.skype.com/CodeBlockEditor\" id=\"x_(codeBlockEditor-[0-9a-f-]{36})\">&nbsp;</p>"
            "<pre class=\"language-([a-z]+)\" itemid=\"\\1\"><code>(.*)</code></pre>$"),
            QRegularExpression::DotMatchesEverythingOption);
        auto m = block.match(textToHtml("```\nint a = 1;\nif (a < 2) {}\n```"));
        QVERIFY(m.hasMatch());
        QCOMPARE(m.captured(2), QString("plaintext"));
        QCOMPARE(m.captured(3), QString("int a = 1;\nif (a &lt; 2) {}"));
        // The language after the fence, when Teams knows it (an alias too); plain text otherwise.
        QCOMPARE(block.match(textToHtml("```python\nx\n```")).captured(2), QString("python"));
        QCOMPARE(block.match(textToHtml("```sh\nls\n```")).captured(2), QString("bash"));
        QCOMPARE(block.match(textToHtml("```klingon\nx\n```")).captured(2), QString("plaintext"));
        // Text around it stays paragraphs; an unclosed block runs to the end, unformatted.
        const QString around = textToHtml("text\n```cpp\nx\n```\nmore");
        QVERIFY(around.startsWith("<p>text</p><p itemtype="));
        QVERIFY(around.endsWith("<code>x</code></pre><p>more</p>"));
        QCOMPARE(block.match(textToHtml("```\nnever closed\n**not bold**")).captured(3), QString("never closed\n**not bold**"));
        // Two blocks get two ids.
        const QString two = textToHtml("```\na\n```\n```\nb\n```");
        QCOMPARE(two.count("CodeBlockEditor"), 2);
    }

    void aReceivedCodeBlocksMarkerParagraphIsNotShown()
    {
        const ParsedContent p = parseContent(codeBlockHtml("echo hi", "bash"));
        QCOMPARE(p.text, QString("echo hi"));
        QVERIFY(!p.richText.contains("CodeBlockEditor"));
        QVERIFY(p.richText.contains("<pre"));
    }

    void webAddressesGoOutAsLinks()
    {
        const auto link = [](const QString &url) {
            return QStringLiteral("<a href=\"%1\" rel=\"noreferrer noopener\" target=\"_blank\" title=\"%1\">%1</a>").arg(url);
        };
        QCOMPARE(textToHtml("see https://example.com/runs/42"), "<p>see " + link("https://example.com/runs/42") + "</p>");
        // An address's "_", "*" and "&" are no formatting; closing punctuation and quotes are not part of it.
        QCOMPARE(textToHtml("https://x.com/a_b_c?q=1&r=*2*"), "<p>" + link("https://x.com/a_b_c?q=1&amp;r=*2*") + "</p>");
        QCOMPARE(textToHtml("(see https://x.com/page)."), "<p>(see " + link("https://x.com/page") + ").</p>");
        QCOMPARE(textToHtml("\"https://x.com\" and <https://y.com>"),
                 "<p>&quot;" + link("https://x.com") + "&quot; and &lt;" + link("https://y.com") + "&gt;</p>");
        // Formatting around an address still works; in a list, a quote and crossed markers too.
        QCOMPARE(textToHtml("**look** https://x.com"), "<p><b>look</b> " + link("https://x.com") + "</p>");
        QCOMPARE(textToHtml("- https://x.com"), "<ul><li>" + link("https://x.com") + "</li></ul>");
        QCOMPARE(textToHtml("**a *b** https://x.com c*"), "<p>**a *b** " + link("https://x.com") + " c*</p>");
        // Inside code it stays code.
        QCOMPARE(textToHtml("`https://x.com`"), QStringLiteral("<p><code>https://x.com</code></p>"));
        QVERIFY(!textToHtml("```\nhttps://x.com\n```").contains("<a "));
        QCOMPARE(textToHtml("https://"), QStringLiteral("<p>https://</p>"));
    }

    void lineBreaksOfPlainTextAreAsBefore()
    {
        QCOMPARE(textToHtml("a\n\nb"), QStringLiteral("<p>a<br><br>b</p>"));
        QCOMPARE(textToHtml("  \n hello \n  "), QStringLiteral("<p>hello</p>"));
        QCOMPARE(textToHtml("one line"), QStringLiteral("<p>one line</p>"));
    }

    // --- and back, for editing ---------------------------------------------------------------------

    void htmlToMarkdownInline_data()
    {
        QTest::addColumn<QString>("html");
        QTest::addColumn<QString>("markdown");
        QTest::newRow("bold, italic, strike, code") << "<p>a <b>b</b> <i>c</i> <s>d</s> <code>e</code></p>" << "a **b** *c* ~~d~~ `e`";
        QTest::newRow("strong and em") << "<strong>x</strong> <em>y</em>" << "**x** *y*";
        QTest::newRow("a line break") << "<p>a<br>b</p>" << "a\nb";
        QTest::newRow("two paragraphs") << "<p>a</p><p>b</p>" << "a\nb";
        QTest::newRow("entities") << "<p>&lt;tag&gt; &amp; co</p>" << "<tag> & co";
        QTest::newRow("a link with a label") << "<a href=\"https://x.org/p?a=1&amp;b=2\">the page</a>" << "the page (https://x.org/p?a=1&b=2)";
        QTest::newRow("a link that is its own label") << "<a href=\"https://x.org\">https://x.org</a>" << "https://x.org";
        QTest::newRow("a mention") << "<p>hi <at id=\"0\">Bob</at></p>" << "hi Bob";
        QTest::newRow("unknown tags are dropped") << "<p>a <span class=\"x\">b</span></p>" << "a b";
        QTest::newRow("whitespace between blocks") << "<p>a</p>  \n  <p>b</p>" << "a\nb";
    }
    void htmlToMarkdownInline()
    {
        QFETCH(QString, html);
        QFETCH(QString, markdown);
        QCOMPARE(htmlToMarkdown(html), markdown);
    }

    void htmlToMarkdownBlocks()
    {
        QCOMPARE(htmlToMarkdown("<ul><li>x</li><li>y</li></ul>"), QStringLiteral("- x\n- y"));
        QCOMPARE(htmlToMarkdown("<ol><li>x</li><li>y</li></ol>"), QStringLiteral("1. x\n2. y"));
        QCOMPARE(htmlToMarkdown("<p>before</p><ul><li>x</li></ul><p>after</p>"), QStringLiteral("before\n- x\nafter"));
        QCOMPARE(htmlToMarkdown("<blockquote>q1<br>q2</blockquote>"), QStringLiteral("> q1\n> q2"));
        QCOMPARE(htmlToMarkdown("<pre>line1\nline &lt;2&gt;</pre>"), QStringLiteral("```\nline1\nline <2>\n```"));
        QCOMPARE(htmlToMarkdown("<pre>a</pre><p>b</p>"), QStringLiteral("```\na\n```\nb"));
        QCOMPARE(htmlToMarkdown(QString()), QString());
    }

    void editingDoesNotLoseTheFormatting_data()
    {
        QTest::addColumn<QString>("typed");
        QTest::newRow("inline") << "**bold** and *italic* and ~~strike~~ and `code`";
        QTest::newRow("bullets") << "- a\n- b";
        QTest::newRow("numbers") << "1. a\n2. b";
        QTest::newRow("quote") << "> quoted";
        QTest::newRow("code block") << "```\nx = 1\n```";
        QTest::newRow("plain lines") << "one\ntwo\nthree";
        QTest::newRow("a mix") << "intro\n- a\n- b\n> q\nend";
        QTest::newRow("accents and symbols") << "è così: 5 < 6 & \"quoted\"";
        QTest::newRow("a link") << "see https://example.com/a_b?x=1&y=2";
    }
    void editingDoesNotLoseTheFormatting()
    {
        QFETCH(QString, typed);
        // Typed -> HTML sent -> HTML shown -> text in the edit box: the same text, and sending it
        // again gives the same HTML.
        const QString html = textToHtml(typed);
        const QString back = htmlToMarkdown(html);
        QCOMPARE(back, typed);
        // (A code block's id is new each time it is sent.)
        static const QRegularExpression id(QStringLiteral("codeBlockEditor-[0-9a-f-]{36}"));
        QCOMPARE(QString(textToHtml(back)).replace(id, "codeBlockEditor-id"), QString(html).replace(id, "codeBlockEditor-id"));
    }

    void linkify_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("html");
        QTest::newRow("url with trailing comma") << "see https://example.com/a?b=1, ok"
            << "see <a href=\"https://example.com/a?b=1\">https://example.com/a?b=1</a>, ok";
        QTest::newRow("markup is escaped") << "<b>&</b>" << "&lt;b&gt;&amp;&lt;/b&gt;";
        QTest::newRow("line breaks") << "a\nb" << "a<br>b";
        QTest::newRow("url in parentheses") << "(http://x.org/p)" << "(<a href=\"http://x.org/p\">http://x.org/p</a>)";
    }
    void linkify()
    {
        QFETCH(QString, text);
        QFETCH(QString, html);
        QCOMPARE(Content::linkify(text), html);
    }

    void parseFilesReadsTheStringEncodedArray()
    {
        const QJsonObject props{{QStringLiteral("files"), QStringLiteral(
            "[{\"fileName\":\"a.pdf\",\"fileType\":\"PDF\",\"objectUrl\":\"https://x/a.pdf\",\"fileInfo\":{\"shareUrl\":\"https://x/s\"}}]")}};
        const QVariantList files = parseFiles(props);
        QCOMPARE(files.size(), 1);
        const QVariantMap f = files.first().toMap();
        QCOMPARE(f.value(QStringLiteral("name")).toString(), QStringLiteral("a.pdf"));
        QCOMPARE(f.value(QStringLiteral("type")).toString(), QStringLiteral("pdf"));
        QCOMPARE(f.value(QStringLiteral("url")).toString(), QStringLiteral("https://x/a.pdf"));
        QCOMPARE(f.value(QStringLiteral("shareUrl")).toString(), QStringLiteral("https://x/s"));
    }

    void parseFilesFallsBackToTitleAndFileUrlAndDropsInsecureLinks()
    {
        const QJsonObject props{{QStringLiteral("files"), QJsonArray{
            QJsonObject{{QStringLiteral("title"), QStringLiteral("notes.txt")},
                        {QStringLiteral("fileInfo"), QJsonObject{{QStringLiteral("fileUrl"), QStringLiteral("https://x/n")}}}},
            QJsonObject{{QStringLiteral("fileName"), QStringLiteral("bad")},
                        {QStringLiteral("objectUrl"), QStringLiteral("http://insecure/bad")}}}}};
        const QVariantList files = parseFiles(props);
        QCOMPARE(files.size(), 2);
        QCOMPARE(files[0].toMap().value(QStringLiteral("name")).toString(), QStringLiteral("notes.txt"));
        QCOMPARE(files[0].toMap().value(QStringLiteral("url")).toString(), QStringLiteral("https://x/n"));
        QCOMPARE(files[0].toMap().value(QStringLiteral("shareUrl")).toString(), QStringLiteral("https://x/n"));
        QCOMPARE(files[1].toMap().value(QStringLiteral("url")).toString(), QString());
        QVERIFY(parseFiles({}).isEmpty());
    }

    void emojiForKey_data()
    {
        QTest::addColumn<QString>("key");
        QTest::addColumn<QString>("emoji");
        QTest::newRow("classic like") << "like" << "👍";
        QTest::newRow("classic heart") << "heart" << "❤️";
        QTest::newRow("code point") << "1f602_facewithtearsofjoy" << "😂";
        QTest::newRow("sequence") << "2764-fe0f_heart" << QString::fromUtf8("❤️");
        // Teams' named emoji, beyond the six classic ones.
        QTest::newRow("named turkey") << "turkey" << "🦃";
        QTest::newRow("named hands in air") << "handsinair" << "🙌";
        QTest::newRow("named party") << "party" << "🥳";
        // An organization's own emoji ("name;<where its picture is stored>"): its name, as Teams writes it.
        QTest::newRow("custom") << "cool-dodge;0-eus-d20-10c645b002795dd5f6d9e1d41e827fd9" << ":cool-dodge:";
        QTest::newRow("unknown name") << "somethingnew" << ":somethingnew:";
        // A name of hexadecimal letters is still a name: code points always come with "_name".
        QTest::newRow("hex-looking name") << "beef" << ":beef:";
        QTest::newRow("empty") << "" << "";
    }
    void emojiForKey()
    {
        QFETCH(QString, key);
        QFETCH(QString, emoji);
        QCOMPARE(Content::emojiForKey(key), emoji);
    }

    void parseTimeReadsIsoWithMilliseconds()
    {
        QCOMPARE(parseTime(QStringLiteral("1970-01-01T00:00:01.500Z")), qint64(1500));
        QCOMPARE(parseTime(QStringLiteral("2026-11-13T07:00:00Z")), QDateTime(QDate(2026, 11, 13), QTime(7, 0), QTimeZone::UTC).toMSecsSinceEpoch());
        QCOMPARE(parseTime(QStringLiteral("not a date")), qint64(0));
        QCOMPARE(parseTime(QString()), qint64(0));
    }

    void isChatMessage_data()
    {
        QTest::addColumn<QString>("type");
        QTest::addColumn<bool>("shown");
        QTest::newRow("text") << "Text" << true;
        QTest::newRow("rich text") << "RichText/Html" << true;
        QTest::newRow("media card") << "RichText/Media_Card" << true;
        QTest::newRow("call event") << "Event/Call" << false;
        QTest::newRow("typing") << "Control/Typing" << false;
        QTest::newRow("member added") << "ThreadActivity/AddMember" << false;
    }
    void isChatMessage()
    {
        QFETCH(QString, type);
        QFETCH(bool, shown);
        QCOMPARE(Content::isChatMessage(type), shown);
    }
};

QTEST_MAIN(ContentTest)
#include "tst_content.moc"
