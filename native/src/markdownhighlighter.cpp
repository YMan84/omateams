#include "markdownhighlighter.h"

#include <QRegularExpression>
#include <QTextCharFormat>
#include <QTextDocument>

MarkdownHighlighter::MarkdownHighlighter(QObject *parent) : QSyntaxHighlighter(parent)
{
    // New colors (a theme switch) show at once.
    connect(this, &MarkdownHighlighter::changed, this, [this] {
        if (document()) rehighlight();
    });
}

void MarkdownHighlighter::setTextDocument(QQuickTextDocument *document)
{
    if (document == m_quickDocument) return;
    m_quickDocument = document;
    setDocument(document ? document->textDocument() : nullptr);
    emit changed();
}

void MarkdownHighlighter::highlightBlock(const QString &text)
{
    QTextCharFormat code;
    code.setForeground(m_codeColor);
    if (m_codeBackground.isValid()) code.setBackground(m_codeBackground);
    QTextCharFormat fence = code;
    fence.setForeground(m_fenceColor);
    QTextCharFormat link;
    link.setForeground(m_linkColor);
    link.setFontUnderline(true);

    // As textToHtml reads it: a line starting with ``` opens a block, the next one closes it.
    const bool inCode = previousBlockState() == InCode;
    if (text.trimmed().startsWith(QLatin1String("```"))) {
        setFormat(0, int(text.size()), fence);
        setCurrentBlockState(inCode ? Text : InCode);
        return;
    }
    if (inCode) {
        setFormat(0, int(text.size()), code);
        setCurrentBlockState(InCode);
        return;
    }
    setCurrentBlockState(Text);
    static const QRegularExpression inlineCode(QStringLiteral("`[^`\\n]+`"));
    static const QRegularExpression url(QStringLiteral("https?://[^\\s<>\"]+[^\\s<>\".,;:!?)\\]'\"]"));
    for (auto it = url.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        setFormat(int(m.capturedStart()), int(m.capturedLength()), link);
    }
    for (auto it = inlineCode.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        setFormat(int(m.capturedStart()), int(m.capturedLength()), code);
    }
}
