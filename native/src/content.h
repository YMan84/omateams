#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVariantList>

// Teams message content: HTML bodies to plain and rich text, files and reactions from the
// message properties. Pure functions, with no network and no state (see tests/tst_content.cpp).
namespace Content {

struct ParsedContent {
    QString text;        // plain text (links shown by their label)
    QString richText;    // the same, escaped, with clickable links (labelled ones too)
    QStringList images;  // remote URLs of pasted pictures / GIFs
    // A reply's quoted message (Teams' Reply blockquote), taken out of text and richText: who
    // wrote it, its text, and its time (ms since the epoch; its id is its time). Empty otherwise.
    QString quoteFrom;
    QString quoteText;
    qint64 quoteTime = 0;
};

// Teams HTML -> plain text, rich text and the images it shows.
ParsedContent parseContent(const QString &html);
// Teams message HTML -> the rich-text subset Qt renders (formatting, lists, links, mentions in bold).
QString sanitizeTeamsHtml(const QString &html);
// Plain text -> safe rich text with clickable links (everything else escaped).
QString linkify(const QString &text);
// HTML -> plain text (entities decoded, inline images removed).
QString htmlToText(const QString &html);
// What the user typed -> the HTML Teams expects for a message body. Markdown, as far as it goes:
// **bold**, *italic* or _italic_, ~~strike~~, `code`, ``` code blocks ```, "- " and "1. " lists and
// "> " quotes; everything else is text (escaped), one <p> with <br> for the line breaks.
QString textToHtml(const QString &text);
// textToHtml, with every "@Name" of a person picked in the message box (`mentions`: [{mri, name}])
// written as Teams' mention (a span with itemtype .../Mention and itemid N, the name without "@"),
// and `mentionList` given properties.mentions' entries, one per span in order: {"@type", itemid, mri,
// mentionType "person", displayName} (OST docs/spec/messages-and-composer.md, as Teams sends them).
// An "@Name" inside code stays text and is no mention.
QString textToHtmlWithMentions(const QString &text, const QVariantList &mentions, QJsonArray *mentionList);
// A code block as Teams sends it (the CodeBlockEditor paragraph and <pre class="language-…"><code>),
// `language` one of Teams' ids or an alias ("py", "sh"), plain text otherwise.
QString codeBlockHtml(const QString &code, const QString &language = {});
// The opposite, for editing a message: the HTML of a message (as our own and the sanitized
// ones are) back to the markup above, so editing does not lose the formatting.
QString htmlToMarkdown(const QString &html);
// properties.files (a JSON array, often encoded as a string) -> [{name, type, url, shareUrl}].
QVariantList parseFiles(const QJsonObject &properties);
// Reaction key ("like", "turkey", "1f602_facewithtearsofjoy") -> emoji; an organization's own emoji
// and unknown names come back as ":name:".
QString emojiForKey(const QString &key);
// The picture of an organization's own emoji ("name;documentId") on the region's media gateway,
// as OST and Teams on the web fetch it (OST docs/spec/custom-emoji.md: {amsV2}/v1/objects/{documentId}
// /views/imgt2). Empty for other keys or without a gateway.
// `animated` asks for its animated version (imgt2_anim: a GIF for an animated emoji).
QString customEmojiPicture(const QString &gateway, const QString &key, bool animated = false);
// ISO 8601 time -> ms since the epoch, 0 when unparsable.
qint64 parseTime(const QString &iso);
// Messages worth showing: text and rich text; not typing, call events, thread changes.
bool isChatMessage(const QString &type);

// A file name from the network -> a path in `dir` that does not exist yet: only the last
// component is used (never a path), a hidden name gets a prefix, "name (1).ext" when taken.
QString uniqueFilePath(const QString &dir, const QString &fileName);
// Teams' reply quote: a blockquote of schema.skype.com/Reply naming the message, its author
// (MRI and name) and a preview; Teams clients show it as a quoted bubble.
QString replyQuoteHtml(const QString &messageId, const QString &authorMri, const QString &authorName, const QString &preview);
// The quote's preview of a message, as Teams writes it (OST docs/spec/messages-and-composer.md): its text
// with each picture (a pasted one, a GIF, a sticker) as " 📷 ", on one line, stopping at 200 characters.
// The plain text no longer knows where its pictures were, so they come after it, where Teams puts a pasted
// one. Teams draws no quote card for an empty preview, so a message that is only a picture needs its camera.
QString replyPreview(const QString &text, int pictures);
// Teams' properties.qtdMsgs for a reply: the quoted message as a JSON string,
// [{messageId, sender, time, replyChainId: null}], the time being the id (OST src/api/messages.rs).
QString quotedMessagesProperty(const QString &messageId, const QString &senderMri);

}
