#include "picturemessage.h"

#include "teamsclient.h"

#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QPointer>

PictureMessage::PictureMessage(TeamsClient *client, const QStringList &files, QObject *parent)
    : QObject(parent), m_client(client), m_files(files)
{
}

QString PictureMessage::prepare()
{
    m_pictures.clear();
    for (const QString &path : std::as_const(m_files)) {
        const QFileInfo info(path);
        QImageReader reader(path);
        const QSize size = reader.size();
        if (!info.isReadable() || !size.isValid()) return tr("Cannot read the picture %1").arg(info.fileName());
        if (info.size() > kMaxBytes) return tr("Picture too large (20 MB at most).");
        m_pictures.append({QString(), info.size(), size, QString::fromLatin1(reader.format()).toLower()});
    }
    return m_files.isEmpty() ? tr("No picture to send.") : QString();
}

void PictureMessage::start()
{
    m_next = 0;
    uploadNext();
}

void PictureMessage::uploadNext()
{
    if (m_next >= m_files.size()) {
        QString html = m_message.bodyHtml;
        QStringList ids;
        for (const Uploaded &p : std::as_const(m_pictures)) {
            html += pictureHtml(p);
            ids << p.id;
        }
        m_client->sendMessage(m_message.conversationId, html, m_message.displayName, m_message.replyToId, m_message.properties, ids);
        emit finished(true, QString());
        return;
    }
    QFile file(m_files[m_next]);
    if (!file.open(QIODevice::ReadOnly)) {
        emit finished(false, tr("Cannot read the picture %1").arg(QFileInfo(file).fileName()));
        return;
    }
    const QByteArray data = file.readAll();
    m_pictures[m_next].bytes = data.size();
    QPointer<PictureMessage> self(this);
    m_client->uploadImage(m_message.conversationId, data, QFileInfo(file).fileName(), [self](const QString &id) {
        if (!self) return;
        if (id.isEmpty()) {
            emit self->finished(false, QString());
            return;
        }
        self->m_pictures[self->m_next++].id = id;
        self->uploadNext();
    });
}

QString PictureMessage::pictureHtml(const Uploaded &p)
{
    // Measured on a Teams client pasting a PNG (OST, 2026-11-20): itemscope is the picture's type;
    // the other types are written the same way.
    const QString url = TeamsClient::imageViewUrl(p.id).toHtmlEscaped();
    const QString id = p.id.toHtmlEscaped();
    return QStringLiteral("<p><img src=\"%1\" itemtype=\"http://schema.skype.com/AMSImage\" itemscope=\"%2\" data-loading-state=\"success\" "
                          "data-inline-image=\"true\" data-file-size=\"%3\" width=\"%4\" height=\"%5\" alt=\"image\" "
                          "aria-description=\"has context menu\" id=\"%6\" itemid=\"%6\" href=\"%1\" target-src=\"%1\"></p>")
        .arg(url, p.format.isEmpty() ? QStringLiteral("png") : p.format.toHtmlEscaped(), QString::number(p.bytes),
             QString::number(p.size.width()), QString::number(p.size.height()), id); // one call: no %N inside a value is read again
}
