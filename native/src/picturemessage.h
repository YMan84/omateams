#pragma once

#include <QJsonObject>
#include <QObject>
#include <QSize>
#include <QStringList>

class TeamsClient;

// One message with pictures, as Teams sends text with a pasted picture: every picture is uploaded to
// the media service first, one after the other, then a single message goes out with the text (bodyHtml)
// and each picture in a paragraph of its own after it, the pictures listed in "amsreferences" (OST
// desktop/src/backend.rs send_rich_media, measured on a Teams client). Nothing is sent when a file
// cannot be read or an upload fails (`pictures-with-the-text`).
class PictureMessage : public QObject
{
    Q_OBJECT
public:
    struct Message {
        QString conversationId, replyToId, displayName;
        QString bodyHtml;       // the quote and the text, already Teams HTML; may be empty
        QJsonObject properties; // mentions, as for any message
    };
    static constexpr qint64 kMaxBytes = 20 * 1024 * 1024;

    PictureMessage(TeamsClient *client, const QStringList &files, QObject *parent = nullptr);

    // Checks every file before anything is uploaded: "" when all can be sent, else what is wrong.
    QString prepare();
    // Where it goes and the text it carries.
    void setMessage(const Message &message) { m_message = message; }
    // Uploads, then sends; finished() says how it went. Call after prepare() returned "".
    void start();

    struct Uploaded {
        QString id;
        qint64 bytes = 0;
        QSize size;
        QString format; // "png", "jpeg", "gif"...
    };
    // A picture's paragraph, as Teams writes a pasted one (OST src/api/messages.rs compose_media_html "pasted").
    static QString pictureHtml(const Uploaded &picture);

signals:
    // sent: the message went to the chat service. Otherwise nothing was sent; `error` says why, or
    // is empty when the client already reported it (a failed upload).
    void finished(bool sent, const QString &error);

private:
    void uploadNext();

    TeamsClient *m_client;
    Message m_message;
    QStringList m_files;
    QList<Uploaded> m_pictures; // one per file, filled by prepare(); the id once uploaded
    int m_next = 0;
};
