// The message box's coloring (src/markdownhighlighter.cpp), on a plain QTextDocument: a code
// block's fence lines and the lines between them, `inline code` and web addresses get their
// colors, the rest none; an unclosed block runs to the end; the text itself never changes.
#include "markdownhighlighter.h"

#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
#include <QtTest>

namespace {
// The color at `pos` of the block holding it (invalid when plain).
QColor colorAt(QTextDocument &doc, int pos)
{
    const QTextBlock block = doc.findBlock(pos);
    for (const QTextLayout::FormatRange &r : block.layout()->formats())
        if (pos - block.position() >= r.start && pos - block.position() < r.start + r.length) return r.format.foreground().color();
    return {};
}
} // namespace

class MarkdownHighlighterTest : public QObject
{
    Q_OBJECT
private slots:
    void codeBlocksInlineCodeAndAddressesAreColored()
    {
        QTextDocument doc;
        doc.documentLayout(); // laid out, as in the message box (a bare document is not, and is not colored)
        MarkdownHighlighter h;
        h.setProperty("codeColor", QColor("#ff0000"));
        h.setProperty("fenceColor", QColor("#00ff00"));
        h.setProperty("linkColor", QColor("#0000ff"));
        h.setDocument(&doc);
        const QString text = "intro `x` and https://x.com\n```bash\nls -la\n```\nafter\n```\nopen";
        doc.setPlainText(text);
        QCOMPARE(doc.toPlainText(), text);
        QCoreApplication::processEvents(); // the first pass runs on the next turn of the event loop
        QVERIFY(!colorAt(doc, 0).isValid());                                   // "intro": plain
        QCOMPARE(colorAt(doc, text.indexOf("`x`") + 1), QColor("#ff0000"));     // inline code
        QCOMPARE(colorAt(doc, text.indexOf("https") + 3), QColor("#0000ff"));   // an address
        QCOMPARE(colorAt(doc, text.indexOf("```bash")), QColor("#00ff00"));     // a fence
        QCOMPARE(colorAt(doc, text.indexOf("ls -la")), QColor("#ff0000"));      // code in the block
        QVERIFY(!colorAt(doc, text.indexOf("after")).isValid());               // closed: plain again
        QCOMPARE(colorAt(doc, text.indexOf("open")), QColor("#ff0000"));        // unclosed: to the end
        // Typing a closing fence later recolors what follows.
        QTextCursor c(&doc);
        c.movePosition(QTextCursor::End);
        c.insertText("\n```\nplain");
        QVERIFY(!colorAt(doc, doc.toPlainText().indexOf("plain")).isValid());
    }
};

QTEST_MAIN(MarkdownHighlighterTest)
#include "tst_markdownhighlighter.moc"
