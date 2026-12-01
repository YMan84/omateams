#pragma once

#include <QColor>
#include <QPointer>
#include <QQuickTextDocument>
#include <QSyntaxHighlighter>

// Colors the message box's text as it is typed, for what textToHtml (content.h) will send
// formatted: a code block (the ``` fence lines, and the lines between them on the code
// background), `inline code`, and web addresses (sent as links). The text itself stays plain:
// only how it looks changes. QML: MarkdownHighlighter { textDocument: input.textDocument }.
class MarkdownHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT
    Q_PROPERTY(QQuickTextDocument *textDocument READ textDocument WRITE setTextDocument NOTIFY changed)
    Q_PROPERTY(QColor codeColor MEMBER m_codeColor NOTIFY changed)
    Q_PROPERTY(QColor codeBackground MEMBER m_codeBackground NOTIFY changed)
    Q_PROPERTY(QColor fenceColor MEMBER m_fenceColor NOTIFY changed)
    Q_PROPERTY(QColor linkColor MEMBER m_linkColor NOTIFY changed)

public:
    enum BlockState { Text = 0, InCode = 1 };

    explicit MarkdownHighlighter(QObject *parent = nullptr);

    QQuickTextDocument *textDocument() const { return m_quickDocument; }
    void setTextDocument(QQuickTextDocument *document);

signals:
    void changed();

protected:
    void highlightBlock(const QString &text) override;

private:
    QPointer<QQuickTextDocument> m_quickDocument;
    QColor m_codeColor, m_codeBackground, m_fenceColor, m_linkColor;
};
