#pragma once

#include <QHash>
#include <QNetworkAccessManager>
#include "showcase.h"
#include <QObject>
#include <QSet>
#include <QSize>
#include <QStringList>

// Images shown in messages (pasted pictures, GIFs), downloaded on demand into the
// cache folder. The skypetoken is attached only to Microsoft's media service hosts
// (same check as purple-teams' teams_uri_is_protected_image()); other images are
// fetched without credentials.
class MediaCache : public QObject
{
    Q_OBJECT
public:
    explicit MediaCache(QObject *parent = nullptr);

    void setSkypeToken(const QString &token) { m_skypeToken = token; }
    // Local file URL for a remote image, or "" while it downloads (or if it failed).
    QString urlFor(const QString &remoteUrl);
    // Whether a downloaded image is a GIF, by its first bytes (a Giphy link ends in ".gif", a GIF
    // uploaded to Teams does not): drawn animated. False until it is downloaded.
    bool isAnimated(const QString &remoteUrl) const { return m_animated.contains(remoteUrl); }
    static bool isGif(const QByteArray &head);
    // A downloaded picture's size in pixels, from its file's header (no decoding), remembered; an
    // invalid size while it is not downloaded (urlFor starts that) or when the file is no picture.
    // The bubble keeps the picture's place at this shape before it is decoded.
    QSize sizeOf(const QString &remoteUrl);
    void clear();

    static bool isProtectedImage(const QUrl &url);

signals:
    void mediaReady(const QString &remoteUrl);

private:
    QString pathFor(const QString &remoteUrl) const;
    void pump();

    NetworkAccess m_nam; // the network, or the showcase's answers (showcase.h)
    QString m_dir;
    QString m_skypeToken;
    QHash<QString, QString> m_known;  // remote URL -> local URL ("" = pending or failed)
    QSet<QString> m_animated;         // remote URLs whose file is a GIF
    QHash<QString, QSize> m_sizes;    // remote URL -> picture size, read from the file once
    QStringList m_queue;
    int m_running = 0;
};
