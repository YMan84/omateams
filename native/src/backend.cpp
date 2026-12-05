#include "backend.h"
#include "agentlauncher.h"
#include "showcase.h"
#include "chatparser.h"
#include "chatrows.h"
#include "connection.h"
#include "content.h"
#include "picturemessage.h"
#include "demo.h"
#include "mediadevices.h"
#include "statecache.h"
#include "startrequest.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QStandardPaths>
#include <QPixmap>
#include <QDesktopServices>
#include <QDir>
#include <QImageReader>
#include <QNetworkReply>
#include <QSaveFile>
#include <QSettings>
#include <QCoreApplication>
#include <QUrlQuery>
#include <QClipboard>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QMimeData>
#include <QDateTime>
#include <QLocale>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextDocumentFragment>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QSet>
#include <QTimeZone>
#include <QTimer>
#include <QVideoSink>
#include <KIdleTime>
#include <unistd.h>
#include <algorithm>

using namespace ChatParser;
using namespace Content;
using namespace StateCache;

namespace {
// Who the reaction lists call us (translated; also what the code looks for to find ourselves in a list).
QString youLabel() { return QCoreApplication::translate("Backend", "You"); }

// Teams' activity feed (mentions, replies, reactions) is this conversation.
constexpr auto kActivityFeed = "48:notifications";
// When opening a conversation, load more pages until this many messages are visible
// (pages can be full of system events), at most kMaxAutoFillPages extra pages.
constexpr int kMinVisibleMessages = 15;
constexpr int kMaxAutoFillPages = 5;
// Incremental sync interval, while the window is active / in the background.
constexpr int kSyncActiveSecs = 5;
constexpr int kSyncBackgroundSecs = 30;
constexpr int kSyncActivePushedSecs = 30;
constexpr int kSyncBackgroundPushedSecs = 120;
}

Backend::Backend(QObject *parent) : QObject(parent)
{
    connect(&m_oauth, &OAuth::ready, this, [this](bool hasSession) {
        if (hasSession) {
            connectChat();
            m_oauth.renewWebSessionIfDue(); // a browser sign-in older than 12 hours is renewed silently, at once
        } else {
            setState(State::SignedOut);
        }
    });
    connect(&m_oauth, &OAuth::deviceCodeReceived, this, [this](const QString &code, const QString &url, const QString &) {
        m_userCode = code;
        m_verificationUrl = url;
        emit deviceCodeChanged();
        setState(State::WaitingForCode);
    });
    // The browser sign-in: a window is open, with no code to show.
    connect(&m_oauth, &OAuth::webLoginStarted, this, [this] {
        m_userCode.clear();
        m_verificationUrl.clear();
        emit deviceCodeChanged();
        setState(State::WaitingForCode);
    });
    connect(&m_oauth, &OAuth::webLoginCancelled, this, [this] { setState(State::SignedOut); });
    connect(&m_oauth, &OAuth::signedIn, this, &Backend::connectChat);
    connect(&m_oauth, &OAuth::failed, this, &Backend::onAuthFailed);

    connect(&m_client, &TeamsClient::skypeTokenReady, this, &Backend::onSkypeToken);
    connect(&m_client, &TeamsClient::selfPropertiesFetched, this, &Backend::handleSelf);
    connect(&m_client, &TeamsClient::conversationsFetched, this, &Backend::handleConversations);
    connect(&m_client, &TeamsClient::messagesFetched, this, &Backend::handleMessages);
    connect(&m_client, &TeamsClient::messageSent, this, [this](const QString &cid) { m_client.fetchMessages(cid); });
    connect(&m_client, &TeamsClient::errorOccurred, this, &Backend::onClientError);
    connect(&m_client, &TeamsClient::chatsAndTeamsFetched, this, &Backend::handleChatsAndTeams);
    connect(&m_client, &TeamsClient::profilesFetched, this, &Backend::handleProfiles);
    connect(&m_client, &TeamsClient::calendarFetched, this, &Backend::handleCalendar);
    connect(&m_client, &TeamsClient::messageChanged, this, [this](const QString &cid) {
        if (cid == m_currentConversationId) m_client.fetchMessages(cid);
    });
    connect(&m_client, &TeamsClient::presenceFetched, this, &Backend::handlePresence);
    connect(this, &Backend::currentConversationChanged, this, &Backend::currentMembersChanged);
    connect(&m_client, &TeamsClient::threadMembersFetched, this, &Backend::handleThreadMembers);
    connect(&m_client, &TeamsClient::customEmojiFetched, this, &Backend::customEmojiFetched);
    connect(&m_client, &TeamsClient::readHorizonsFetched, this, [this](const QString &cid, const QJsonObject &o) {
        m_probing.remove(cid); // a probe that was answered: we are in that chat
        if (cid != m_currentConversationId) return;
        // {"consumptionhorizons": [{"id": <MRI>, "consumptionhorizon": "<message id>;<time>;<client id>"}]}
        QList<qint64> others;
        const QString self = selfMri();
        for (const auto &v : o.value(QLatin1String("consumptionhorizons")).toArray()) {
            const QJsonObject h = v.toObject();
            if (h.value(QLatin1String("id")).toString() == self) continue;
            others << h.value(QLatin1String("consumptionhorizon")).toString().section(QLatin1Char(';'), 0, 0).toLongLong();
        }
        m_messages.setReadHorizons(others);
    });
    // Activity can be reported only once the device is registered.
    connect(&m_client, &TeamsClient::presenceEndpointRegistered, this, [this] {
        m_reportedActive = m_systemIdle; // the opposite of what is due, so the first update reports
        updateActivity();
    });
    connect(&m_client, &TeamsClient::usersFound, this, [this](const QString &, const QJsonArray &users) {
        QVariantList results;
        const QString self = selfMri();
        for (const auto &v : users) {
            QJsonObject u = v.toObject();
            if (u.contains(QLatin1String("nodeProfileData"))) u = u.value(QLatin1String("nodeProfileData")).toObject();
            const QString mri = u.value(QLatin1String("mri")).toString();
            if (mri.isEmpty() || mri == self) continue;
            const QString name = u.value(QLatin1String("displayName")).toString();
            if (!name.isEmpty()) {
                QString email = u.value(QLatin1String("email")).toString();
                if (email.isEmpty()) email = u.value(QLatin1String("userPrincipalName")).toString();
                m_people.insert(mri, {name, u.value(QLatin1String("givenName")).toString(), email,
                                      u.value(QLatin1String("jobTitle")).toString(), u.value(QLatin1String("department")).toString()});
            }
            results << QVariantMap{{QStringLiteral("mri"), mri}, {QStringLiteral("name"), name},
                                   {QStringLiteral("email"), u.value(QLatin1String("email")).toString()}};
        }
        m_peopleResults = results;
        emit peopleResultsChanged();
    });
    connect(&m_client, &TeamsClient::chatCreated, this, [this](const QString &id) {
        selectConversation(id, m_pendingChatTitle);
        emit openConversationRequested(id);
        m_client.fetchConversations(); // brings the new chat into the list
    });
    connect(&m_client, &TeamsClient::reactionFailed, this, [this](const QString &cid) {
        // Put back what the server has.
        if (cid == m_currentConversationId) m_client.fetchMessages(cid);
    });

    m_filteredConversations.setSourceModel(&m_conversations);
    const auto recount = [this] {
        const int n = m_conversations.unreadCount();
        if (n == m_unreadCount) return;
        m_unreadCount = n;
        emit unreadCountChanged();
    };
    connect(&m_conversations, &QAbstractItemModel::dataChanged, this, recount);
    connect(&m_conversations, &QAbstractItemModel::rowsInserted, this, recount);
    connect(&m_conversations, &QAbstractItemModel::rowsRemoved, this, recount);
    connect(&m_conversations, &QAbstractItemModel::modelReset, this, recount);
    m_filteredConversations.setFilterRole(ConversationModel::TitleRole);
    m_filteredConversations.setFilterCaseSensitivity(Qt::CaseInsensitive);

    m_avatarBatch.setSingleShot(true);
    m_avatarBatch.setInterval(250);
    connect(&m_avatars, &AvatarCache::avatarReady, this, [this] { if (!m_avatarBatch.isActive()) m_avatarBatch.start(); });
    connect(&m_avatarBatch, &QTimer::timeout, this, [this] { ++m_avatarRevision; emit avatarsChanged(); });

    m_mediaBatch.setSingleShot(true);
    m_mediaBatch.setInterval(250);
    connect(&m_media, &MediaCache::mediaReady, this, [this] { if (!m_mediaBatch.isActive()) m_mediaBatch.start(); });
    connect(&m_mediaBatch, &QTimer::timeout, this, [this] { ++m_mediaRevision; emit mediaChanged(); });

    // Availability changes slowly: purple-teams polls it every 60 s too.
    m_presenceTimer.setInterval(std::chrono::seconds(60));
    connect(&m_presenceTimer, &QTimer::timeout, this, &Backend::pollPresence);

    connect(&m_client, &TeamsClient::imageUploading, this, [this](bool busy) { m_uploading = busy; emit uploadingChanged(); });
    connect(&m_files, &FileUploader::progress, this, [this](double f) { m_uploadProgress = f; emit uploadingChanged(); });
    connect(&m_files, &FileUploader::failed, this, [this](const QString &message) {
        setError(message);
        emit uploadingChanged();
        m_fileSending = false;
        startNextFile();
    });
    connect(&m_files, &FileUploader::uploaded, this, [this](const QJsonObject &entry) {
        emit uploadingChanged();
        // properties.files is a JSON array encoded as a string, as Teams sends it.
        const QString files = QString::fromUtf8(QJsonDocument(QJsonArray{entry}).toJson(QJsonDocument::Compact));
        m_client.sendMessage(m_uploadConversation, QString(), m_selfDisplayName, m_uploadReplyTo,
                             {{QStringLiteral("files"), files}});
        m_fileSending = false;
        startNextFile();
    });
    connect(&m_nativeCall, &NativeCall::stateChanged, this, &Backend::nativeCallChanged);
    connect(&m_nativeCall, &NativeCall::activeChanged, this, &Backend::nativeCallChanged);
    connect(&m_nativeCall, &NativeCall::videoChanged, this, &Backend::nativeCallChanged);
    connect(&m_nativeCall, &NativeCall::stateChanged, this, [this] {
        // A video call: the camera goes on as soon as the media transport is up.
        if (m_cameraWhenConnected && m_nativeCall.mediaConnected()) { m_cameraWhenConnected = false; m_nativeCall.setCameraEnabled(true); }
        if (!m_nativeCall.isActive()) m_cameraWhenConnected = false;
    });
    // Screen sharing: the portal's stream goes into the call; the call ending drops it.
    connect(&m_screenCast, &ScreenCastPortal::ready, this, [this](int fd, unsigned node) {
        if (m_nativeCall.isActive()) m_nativeCall.startScreenShare(fd, node);
        else { ::close(fd); m_screenCast.stop(); }
        emit nativeCallChanged();
    });
    connect(&m_screenCast, &ScreenCastPortal::failed, this, [this](const QString &message) { setError(message); emit nativeCallChanged(); });
    connect(&m_screenCast, &ScreenCastPortal::closed, this, [this] { m_nativeCall.stopScreenShare(); emit nativeCallChanged(); });
    // A camera or share that failed during a call: only it stopped, said in the error line.
    connect(&m_nativeCall, &NativeCall::sourceFailed, this, [this](const QString &message) {
        if (!m_nativeCall.screenShareEnabled()) m_screenCast.stop();
        setError(message);
        emit nativeCallChanged();
    });
    connect(&m_nativeCall, &NativeCall::activeChanged, this, [this] { if (!m_nativeCall.isActive()) m_screenCast.stop(); });
    connect(&m_trouter, &Trouter::callAgentRequest, this, [this](const QString &url, const QJsonObject &body) {
        m_nativeCall.handleCallback(url, body);
    });
    connect(&m_trouter, &Trouter::eventMessage, this, &Backend::handleEvent);
    connect(&m_trouter, &Trouter::presence, this, &Backend::handlePresence);
    connect(&m_trouter, &Trouter::incomingCall, this, [this](const QString &mri, const QString &name, const QJsonObject &notification) {
        const QString who = !name.isEmpty() ? name : m_people.value(mri).displayName;
        // Native ringing: attach to the call, play the ringtone, offer answer/decline.
        m_nativeCall.incoming({m_client.tokens().skypeToken, selfMri(), m_selfDisplayName, m_trouter.endpointId(), m_trouter.surl()}, notification);
        if (!m_nativeCall.isIncoming()) return;
        m_declinedHere = false;
        m_notifier.ringing(who, m_nativeCall.callId(), notificationPicture(mri));
    });
    connect(&m_nativeCall, &NativeCall::incomingChanged, this, [this] {
        if (!m_nativeCall.isIncoming()) {
            // Answered (the call goes on) or declined here: the card goes. Otherwise it was missed,
            // and its card opens the call's chat, or the one with the caller.
            QString chat = m_nativeCall.threadId();
            if (chat.isEmpty())
                for (const ConversationItem &c : m_conversations.items())
                    if (c.type == QLatin1String("oneToOne") && c.peerMri == m_nativeCall.peerMri()) { chat = c.id; break; }
            m_notifier.stoppedRinging(m_nativeCall.isActive() || m_declinedHere, m_nativeCall.peerName(), chat);
        }
        emit nativeCallChanged();
    });
    connect(&m_trouter, &Trouter::connectedChanged, this, [this] { emit realtimeChanged(); scheduleSync(); });
    // OMATEAMS_AUTOTEST=1: an unattended native test call (echo bot) once the push channel is
    // up, hung up after 45 s; the stats in the log tell whether audio flowed both ways.
    connect(&m_trouter, &Trouter::connectedChanged, this, [this](bool connected) {
        static bool done = false;
        if (!connected || done || !qEnvironmentVariableIsSet("OMATEAMS_AUTOTEST")) return;
        done = true;
        QTimer::singleShot(std::chrono::seconds(3), this, [this] {
            qInfo() << "autotest: starting the native test call";
            startNativeTestCall();
            QTimer::singleShot(std::chrono::seconds(45), this, [this] { qInfo() << "autotest: hanging up"; hangUpNativeCall(); });
        });
    });
    m_eventSync.setSingleShot(true);
    m_eventSync.setInterval(300);
    connect(&m_eventSync, &QTimer::timeout, this, &Backend::sync);
    m_typingExpire.setSingleShot(true);
    m_typingExpire.setInterval(std::chrono::seconds(6));
    connect(&m_typingExpire, &QTimer::timeout, this, [this] { m_typingText.clear(); emit typingChanged(); });

    m_syncTimer.setSingleShot(true);
    connect(&m_syncTimer, &QTimer::timeout, this, &Backend::sync);
    // Away after this long without keyboard or mouse input anywhere on the desktop, as in the
    // Teams client; not after this long without the OmaTeams window in front.
    KIdleTime *idle = KIdleTime::instance();
    m_idleTimeoutId = idle->addIdleTimeout(std::chrono::minutes(5));
    connect(idle, &KIdleTime::timeoutReached, this, [this, idle](int id) {
        if (id != m_idleTimeoutId) return;
        m_systemIdle = true;
        idle->catchNextResumeEvent(); // one shot: asked again at every idle period
        updateActivity();
    });
    connect(idle, &KIdleTime::resumingFromIdle, this, [this] { m_systemIdle = false; updateActivity(); });
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState s) {
        if (s != Qt::ApplicationActive) return;
        // Back to the window: catch up now and mark the open chat as read.
        sync();
        markCurrentRead();
    });

    m_skypeRenewTimer.setSingleShot(true);
    connect(&m_skypeRenewTimer, &QTimer::timeout, this, &Backend::connectChat);
    m_reconnectTimer.setSingleShot(true);
    connect(&m_reconnectTimer, &QTimer::timeout, this, &Backend::connectChat);
    // Channels shown among the chats follow every change of the channels (cache, teams, activity, read).
    m_channelsInChats = QSettings().value(QStringLiteral("chatList/channels")).toStringList();
    connect(&m_channels, &QAbstractItemModel::modelReset, this, &Backend::syncChannelsInChats);
    connect(&m_channels, &QAbstractItemModel::dataChanged, this, &Backend::syncChannelsInChats);
    connect(&m_channels, &QAbstractItemModel::rowsInserted, this, &Backend::syncChannelsInChats);
    // The chats file of the atom launcher's `ot` follows the chat list and the channels.
    m_chatRowsTimer.setSingleShot(true);
    m_chatRowsTimer.setInterval(std::chrono::seconds(1));
    connect(&m_chatRowsTimer, &QTimer::timeout, this, &Backend::writeChatRows);
    for (QAbstractItemModel *model : {static_cast<QAbstractItemModel *>(&m_conversations), static_cast<QAbstractItemModel *>(&m_channels)}) {
        const auto later = [this] { m_chatRowsTimer.start(); };
        connect(model, &QAbstractItemModel::modelReset, this, later);
        connect(model, &QAbstractItemModel::dataChanged, this, later);
        connect(model, &QAbstractItemModel::rowsInserted, this, later);
        connect(model, &QAbstractItemModel::rowsRemoved, this, later);
        connect(model, &QAbstractItemModel::rowsMoved, this, later);
    }
    connect(this, &Backend::deviceCodeChanged, this, &Backend::updateConnection);

    m_cacheSaveTimer.setSingleShot(true);
    m_cacheSaveTimer.setInterval(std::chrono::seconds(3));
    connect(&m_cacheSaveTimer, &QTimer::timeout, this, &Backend::saveStateCache);
    // The message database, and the JSON cache of earlier versions imported into it once.
    m_store = std::make_unique<MessageStore>(storePath());
    if (const int imported = m_store->importJsonFolder(cacheDir() + QStringLiteral("/messages")))
        qInfo() << "imported" << imported << "cached messages into the database";
    m_crawler = std::make_unique<HistoryCrawler>(
        [this](const QString &cid, qint64 before, int size) { m_client.fetchHistoryPage(cid, before, size); },
        [this](const QString &cid, const QJsonArray &arr) {
            qint64 oldestRaw = 0;
            m_store->save(cid, parseMessages(selfContext(), arr, &oldestRaw));
        });
    m_crawler->setStore(m_store.get());
    connect(&m_client, &TeamsClient::historyPageFetched, m_crawler.get(), &HistoryCrawler::pageArrived);
    connect(m_crawler.get(), &HistoryCrawler::historyChanged, this, [this](const QString &cid) {
        if (cid != m_currentConversationId) return;
        emit fullHistoryChanged();
        if (!m_chatFilter.isEmpty()) runChatSearch(); // the crawl brought older messages to search
    });
    connect(this, &Backend::currentConversationChanged, this, &Backend::fullHistoryChanged);
    loadStateCache();
    m_indexTimeout.setSingleShot(true);
    m_indexTimeout.setInterval(std::chrono::seconds(8));
    connect(&m_indexTimeout, &QTimer::timeout, this, [this] { if (!m_indexQueue.isEmpty()) { m_indexQueue.removeFirst(); indexNext(); } });

    // Showcase mode: a session in memory (never the keychain); the timeline opens chats and threads.
    if (Showcase::active()) {
        m_oauth.setTokenStore(Showcase::tokenStore());
        connect(Showcase::Hub::instance(), &Showcase::Hub::openConversation, this, &Backend::openConversationRequested);
        connect(Showcase::Hub::instance(), &Showcase::Hub::openThread, this, [this](const QString &postId) {
            openThread(postId);
            emit jumpedTo(QString(), postId, QString()); // the chat page shows the thread column for it
        });
    }
    m_oauth.loadStoredSession();
}

void Backend::setState(State s)
{
    if (m_state == s) return;
    m_state = s;
    emit stateChanged();
    updateConnection();
}

void Backend::updateConnection()
{
    if (m_crawler) m_crawler->setActive(m_state == State::Connected && m_listLoaded && !m_offline);
    const bool signedOut = m_state == State::SignedOut || m_state == State::WaitingForCode;
    const QString line = Connection::statusLine(!signedOut, m_listLoaded, m_offline, m_sessionEnded, m_status);
    const bool login = Connection::showLoginPage(signedOut, m_sessionEnded, m_state == State::WaitingForCode && !m_userCode.isEmpty());
    if (line == m_connectionStatus && login == m_loginPageShown) return;
    m_connectionStatus = line;
    m_loginPageShown = login;
    emit connectionChanged();
}

void Backend::writeChatRows()
{
    if (Demo::enabled()) return; // made-up names have no business in the launcher
    const QString rows = chatRows(m_conversations.items(), m_channels.items(), m_channelPreviews);
    if (rows == m_chatRowsWritten) return;
    QDir().mkpath(cacheDir());
    // Written whole and then put in place: the launcher never reads half a file.
    QSaveFile file(chatRowsPath()); // in cacheDir()
    if (!file.open(QIODevice::WriteOnly)) return;
    file.write(rows.toUtf8());
    if (file.commit()) m_chatRowsWritten = rows;
}

QString Backend::reactionPicture(const QString &key, bool animated)
{
    return m_media.urlFor(Content::customEmojiPicture(m_client.mediaGateway(), key, animated));
}

void Backend::setChannelInChats(const QString &id, bool shown)
{
    if (shown == m_channelsInChats.contains(id) || !m_channels.find(id)) return;
    if (shown) m_channelsInChats.append(id);
    else m_channelsInChats.removeAll(id);
    QSettings().setValue(QStringLiteral("chatList/channels"), m_channelsInChats);
    if (!shown) m_conversations.remove(id);
    syncChannelsInChats();
    emit channelsInChatsChanged();
}

void Backend::syncChannelsInChats()
{
    for (const QString &id : std::as_const(m_channelsInChats)) {
        const ChannelItem *channel = m_channels.find(id);
        if (!channel) continue; // not known yet (the teams come after the chats): a cached row stays as it is
        const ConversationItem *existing = m_conversations.find(id);
        const ConversationItem row = channelAsChat(*channel, m_channelPreviews.value(id, existing ? existing->preview : QString()));
        // Only a change moves the row: an upsert takes it out and puts it back.
        if (existing && existing->type == row.type && existing->title == row.title && existing->preview == row.preview
            && existing->lastActivity == row.lastActivity && existing->unread == row.unread && existing->pinned)
            continue;
        m_conversations.upsert(row);
    }
}

void Backend::scheduleReconnect(const QString &why)
{
    ++m_reconnectAttempts;
    const int secs = Connection::retryDelaySecs(m_reconnectAttempts);
    qWarning().noquote() << "connection failed, trying again in" << secs << "s:" << why;
    m_offline = true;
    m_reconnectTimer.start(std::chrono::seconds(secs));
    updateConnection();
}

void Backend::setStatus(const QString &s)
{
    if (m_status == s) return;
    m_status = s;
    qInfo().noquote() << "status:" << s;
    emit statusMessageChanged();
    updateConnection();
}

void Backend::setError(const QString &e)
{
    if (!e.isEmpty()) qWarning().noquote() << "error:" << e;
    if (m_error == e) return;
    m_error = e;
    emit errorMessageChanged();
}

void Backend::startLogin()
{
    setError({});
    // The browser sign-in of Teams on the web by default: it works where the tenant blocks the device
    // code flow. OMATEAMS_SIGNIN=device brings the device code flow back.
    if (qEnvironmentVariable("OMATEAMS_SIGNIN") == QLatin1String("device")) m_oauth.startDeviceLogin();
    else m_oauth.startWebLogin();
}

void Backend::cancelLogin()
{
    m_oauth.cancelDeviceLogin();
    m_oauth.cancelWebLogin();
    setState(State::SignedOut);
}

void Backend::copyToClipboard(const QString &text)
{
    QGuiApplication::clipboard()->setText(text);
}

void Backend::connectChat()
{
    // Also used to renew the skypetoken: only the first time it changes what the UI shows.
    if (m_state != State::Connected) setState(State::Connecting);
    setStatus(tr("Connecting..."));
    m_oauth.accessToken(QStringLiteral("https://api.spaces.skype.com"), [this](const QString &token) {
        m_client.fetchSkypeToken(token);
    });
}

void Backend::onSkypeToken(const QString &token, const QString &region, int expiresInSecs)
{
    TeamsTokens t = m_client.tokens();
    t.skypeToken = token;
    t.region = region;
    m_client.setTokens(t);
    m_media.setSkypeToken(token);
    m_trouter.setSkypeToken(token);
    // Renew 5 minutes early; authsvc normally grants about a day.
    if (expiresInSecs > 600) m_skypeRenewTimer.start(std::chrono::seconds(expiresInSecs - 300));

    if (m_state == State::Connected) return;
    m_offline = false;
    m_sessionEnded = false;
    m_reconnectAttempts = 0;
    m_reconnectTimer.stop();
    setState(State::Connected);
    m_trouter.start(token, [this](std::function<void(const QString &)> cb) {
        m_oauth.accessToken(QStringLiteral("https://api.spaces.skype.com"), std::move(cb));
    });
    // This device counts as an active Teams client (otherwise you look offline).
    presenceToken([this](const QString &t) { m_client.registerPresenceEndpoint(m_trouter.endpointId(), t); });
    setError({});
    setStatus(tr("Loading profile..."));
    // Conversations are loaded once we know who "self" is (handleSelf), since
    // one-to-one chat titles depend on it.
    m_client.fetchSelfProperties();
}

void Backend::onAuthFailed(const QString &message, bool sessionLost)
{
    setError(message);
    // A file waiting for its token will never start: free the queue.
    m_fileQueue.clear();
    m_fileSending = false;
    if (sessionLost) {
        // The session ended while the app ran (the silent sign-in did not work): the chats stay on
        // screen to be read, and a banner asks to sign in again (connection.h).
        const bool hadSession = m_state == State::Connecting || m_state == State::Connected || m_state == State::Starting;
        stopSession();
        if (hadSession) m_sessionEnded = true;
        setState(State::SignedOut);
        updateConnection();
    } else if (m_state == State::WaitingForCode || m_state == State::Starting) {
        setState(State::SignedOut);
    } else if (m_state == State::Connecting) {
        // The token could not be renewed for another reason (no network): try again later.
        scheduleReconnect(message);
    }
}

void Backend::onClientError(const QString &context, int httpStatus, const QString &message)
{
    // A page of "Keep full history": it waits and asks again, quietly.
    if (context == QLatin1String("history")) {
        qInfo().noquote() << "full history page failed:" << QStringLiteral("HTTP %1").arg(httpStatus) << message.left(200);
        m_crawler->pageFailed();
        return;
    }
    // The organization's emoji (a policy may refuse them): the picker goes without, asked again next session.
    if (context == QLatin1String("custom emoji")) {
        qInfo().noquote() << "organization emoji not had:" << QStringLiteral("HTTP %1").arg(httpStatus) << message.left(200);
        return;
    }
    // A team roster (the @mention list of its channels): the list stays empty, asked again next session.
    if (context == QLatin1String("team roster")) {
        qInfo().noquote() << "team roster not had:" << QStringLiteral("HTTP %1").arg(httpStatus) << message.left(200);
        return;
    }
    // Asked before the connection is up (a chat opened from the cache, say): it is asked again once
    // connected, so this is neither an error nor a failed connection.
    if (m_state != State::Connected && Connection::isNotConnectedYet(message)) return;
    // A page fetched for the search index only: skip that chat quietly, go on with the next.
    if (!m_indexQueue.isEmpty() && message.contains(QString::fromLatin1(QUrl::toPercentEncoding(m_indexQueue.first())))) {
        m_indexQueue.removeFirst();
        indexNext();
        return;
    }
    // The service says we are no longer in this chat (403 AclCheckFailed): it can never be read or marked read, so it is
    // read for good, and opening it says why. That is not an error to report.
    // The service refuses the "hidden" property of some chats (400 "not allowed"): they are hidden on this computer instead.
    const ChatExclusions::ErrorAction action = ChatExclusions::classifyError(context, httpStatus, message);
    if (action.kind == ChatExclusions::ErrorAction::NotMember) {
        markNotMember(action.id);
        if (action.id == m_currentConversationId) setStatus({});
        return;
    }
    // Read markers that could not be had (a chat without them, throttling, a network error): logged,
    // not shown; a probe is asked again next session.
    if (action.kind == ChatExclusions::ErrorAction::Quiet) {
        m_probing.remove(action.id);
        qInfo().noquote() << "read markers not had for" << action.id << QStringLiteral("(HTTP %1)").arg(httpStatus);
        return;
    }
    if (action.kind == ChatExclusions::ErrorAction::HideRefused) {
        if (!action.id.isEmpty()) hideLocally(action.id);
        return;
    }
    // A status the service did not take: read back the real one (setMyAvailability showed it at once).
    if (context == QLatin1String("status")) pollPresence();
    // Without the profile the list still works, only one-to-one titles are less precise.
    if (context == QLatin1String("profile")) m_client.fetchConversations();
    // The device registration expired (purple-teams notes this too): register it again.
    if (context == QLatin1String("presence (activity)") && httpStatus == 404) {
        presenceToken([this](const QString &t) { m_client.registerPresenceEndpoint(m_trouter.endpointId(), t); });
        return;
    }
    // Names and teams: a dropped connection (no HTTP status) is worth another try.
    const bool peopleCall = context == QLatin1String("profiles") || context == QLatin1String("teams and chats");
    if (peopleCall && httpStatus == 0 && m_peopleRetries < 2) {
        ++m_peopleRetries;
        QTimer::singleShot(std::chrono::seconds(3 * m_peopleRetries), this, &Backend::loadPeople);
        return;
    }
    if (httpStatus == 401 && context != QLatin1String("authsvc")) {
        setStatus(tr("Chat session expired, renewing..."));
        connectChat();
        return;
    }
    // Connecting failed (no network, the service not answering): the cached list stays, the status
    // line says it is offline, and it is tried again (connection.h).
    if (m_state == State::Connecting) {
        scheduleReconnect(QStringLiteral("%1%2: %3").arg(context, httpStatus ? QStringLiteral(" (HTTP %1)").arg(httpStatus) : QString(), message));
        return;
    }
    setError(QStringLiteral("%1%2: %3")
                 .arg(context, httpStatus ? QStringLiteral(" (HTTP %1)").arg(httpStatus) : QString(), message));
}

void Backend::stopSession()
{
    m_fileQueue.clear();
    m_fileSending = false;
    m_peopleLoaded = false;
    m_skypeRenewTimer.stop();
    m_reconnectTimer.stop();
    m_reconnectAttempts = 0;
    m_offline = false;
    m_listLoaded = false;
    m_syncTimer.stop();
    m_presenceTimer.stop();
    m_reportedActive = false;
    m_trouter.stop();
    m_client.setTokens({});
}

void Backend::resetChatState()
{
    stopSession();
    m_sessionEnded = false;
    m_indexedAll = false;
    m_indexQueue.clear();
    m_lastSyncMs = 0;
    m_chatMembers.clear();
    m_teamMembers.clear();
    m_teamMembersAsked.clear();
    m_exclusions = ChatExclusions();
    m_probeQueue.clear();
    m_probed.clear();
    m_probing.clear();
    m_people.clear();
    m_channelIds.clear();
    m_channels.setItems({});
    m_calendar.setItems({});
    m_avatars.clear();
    m_media.clear();
    m_presence.clear();
    m_typingText.clear();
    m_lastTypingSent.clear();
    m_peopleResults.clear();
    m_conversations.setItems({});
    m_messages.setItems({});
    m_currentConversationId.clear();
    m_currentConversationTitle.clear();
    m_selfSkypeName.clear();
    m_selfDisplayName.clear();
    emit currentConversationChanged();
    emit selfChanged();
}

void Backend::setConversationFilter(const QString &text)
{
    m_filteredConversations.setFilterFixedString(text.trimmed());
}

void Backend::refresh()
{
    if (m_state != State::Connected) return;
    setStatus(tr("Refreshing..."));
    m_client.fetchConversations();
    if (!m_currentConversationId.isEmpty() && !currentChatRemoved()) m_client.fetchMessages(m_currentConversationId);
}

void Backend::logout()
{
    m_oauth.signOut();
    SignInHelper::forgetSession(); // the Microsoft session of the sign-in window goes too
    QDir(cacheDir()).removeRecursively(); // nothing of the account stays on disk
    m_store->destroy();                   // its messages neither
    m_store = std::make_unique<MessageStore>(storePath());
    m_crawler->setStore(m_store.get());
    resetChatState();
    setError({});
    setStatus({});
    setState(State::SignedOut);
    updateConnection();
}

void Backend::setChatFilter(const QString &text)
{
    if (m_chatFilter == text) return;
    m_chatFilter = text;
    emit chatFilterChanged();
    runChatSearch();
}

void Backend::runChatSearch()
{
    QVector<MessageItem> hits;
    int total = 0;
    if (!m_chatFilter.trimmed().isEmpty() && !m_currentConversationId.isEmpty()) {
        hits = m_store->searchConversation(m_currentConversationId, m_chatFilter, kChatHits, &total);
        if (currentIsChannel()) {
            // A post found shows its count of replies; a reply found links to its thread (rootId).
            QStringList posts;
            for (const auto &m : std::as_const(hits))
                if (m.rootId.isEmpty() || m.rootId == m.id) posts << m.id;
            const QHash<QString, int> counts = m_store->replyCounts(m_currentConversationId, posts);
            for (auto &m : hits)
                if (m.rootId.isEmpty() || m.rootId == m.id) m.replyCount = counts.value(m.id);
        }
    }
    m_chatHits.setItems(hits);
    m_chatHitCount = total;
    emit chatHitsChanged();
}

void Backend::selectConversation(const QString &id, const QString &fallbackTitle)
{
    if (id != m_currentConversationId) setChatFilter(QString());
    if (id == m_currentConversationId) return;
    m_currentConversationId = id;
    if (const ChannelItem *ch = m_channels.find(id)) {
        m_currentConversationTitle = ch->teamName + QStringLiteral(" › ") + ch->name;
    } else {
        const ConversationItem *conv = m_conversations.find(id);
        m_currentConversationTitle = conv ? conv->title : (fallbackTitle.isEmpty() ? id : fallbackTitle);
    }
    m_messages.setItems({});
    m_messages.setTracksReads(!m_channels.find(id)); // a chat's read positions: my newest message's mark
    m_replies.clear(); // before the cache: a channel's cache brings its threads' replies
    m_oldestLoadedMs = 0;
    m_hasMoreHistory = false;
    m_loadingOlder = false;
    m_autoFillPages = 0;
    m_awayFromNewest = false;
    loadMessagesCache(id);
    emit historyChanged();
    closeThread();
    emit currentConversationChanged();
    emit currentChatRemovedChanged();
    // A chat we are no longer in: the service refuses its messages, there is nothing to load.
    if (m_exclusions.isNotMember(id)) { setStatus({}); return; }
    // Not connected yet: the cached messages are shown, and fetched once the chat list is in
    // (handleConversations), when it is known who "me" is.
    m_currentNeedsFetch = !m_listLoaded;
    if (m_currentNeedsFetch) return;
    setStatus(tr("Loading messages..."));
    m_client.fetchMessages(id);
    if (!m_channelIds.contains(id)) m_client.fetchReadHorizons(id);
    fetchTeamMembers();
}

void Backend::sendMessage(const QString &text)
{
    if (m_currentConversationId.isEmpty() || text.trimmed().isEmpty()) return;
    QJsonObject properties;
    const QString quote = takeQuote(false, &properties);
    m_client.sendMessage(m_currentConversationId, quote + textToHtml(text), m_selfDisplayName, QString(), properties);
}

void Backend::handleSelf(const QJsonObject &props)
{
    // purple-teams: teams_got_self_details(); userDetails is a JSON object encoded as a string.
    m_selfSkypeName = props.value(QLatin1String("skypeName")).toString();
    const QJsonObject details = QJsonDocument::fromJson(props.value(QLatin1String("userDetails")).toString().toUtf8()).object();
    QString name = details.value(QLatin1String("name")).toString();
    if (name.isEmpty() || name == m_selfSkypeName) name = details.value(QLatin1String("upn")).toString();
    m_selfDisplayName = name;
    m_selfUpn = details.value(QLatin1String("upn")).toString();
    emit selfChanged();
    m_avatars.configure(selfMri(), m_client.tokens().region.isEmpty() ? QStringLiteral("apac") : m_client.tokens().region,
                        [this](std::function<void(const QString &)> cb) {
                            m_oauth.accessToken(QStringLiteral("https://api.spaces.skype.com"), std::move(cb));
                        });
    setStatus(tr("Loading conversations..."));
    m_client.fetchConversations();
}

void Backend::handleConversations(const QJsonArray &arr, bool incremental)
{
    if (!incremental) {
        QVector<ConversationItem> items;
        items.reserve(arr.size());
        for (const auto &v : arr) {
            ConversationItem it;
            bool fromOther = false;
            if (!parseConversation(selfContext(), v.toObject(), it, fromOther)) continue;
            m_lastSyncMs = qMax(m_lastSyncMs, it.lastActivity);
            if (m_channelIds.contains(it.id)) {
                m_channelPreviews.insert(it.id, it.preview);
                m_channels.updateActivity(it.id, it.lastActivity, it.unread);
            } else if (applyExclusions(it)) items.push_back(it);
        }
        m_conversations.setItems(items);
        syncChannelsInChats();
        probeUnreadChats(items);
        m_listLoaded = true;
        setStatus(tr("Conversations: %1").arg(items.size()));
        // A chat opened from the cache before the connection was up: its messages now.
        if (m_currentNeedsFetch && !m_currentConversationId.isEmpty() && !currentChatRemoved()) {
            m_currentNeedsFetch = false;
            m_client.fetchMessages(m_currentConversationId);
            if (!m_channelIds.contains(m_currentConversationId)) m_client.fetchReadHorizons(m_currentConversationId);
            fetchTeamMembers();
        }
        scheduleSync();
        m_cacheSaveTimer.start();
        // Names, members and teams once per session (the cache has them too, but the
        // presence polling and fresh members start from here).
        if (!m_peopleLoaded) { m_peopleLoaded = true; loadPeople(); loadCustomEmoji(); }
        // Demo mode: a chat open from the start, for screenshots.
        if (Demo::enabled() && !items.isEmpty() && m_currentConversationId.isEmpty()) {
            QString first = items.first().id;
            for (const ConversationItem &c : std::as_const(items)) if (!c.preview.isEmpty() && c.type != QLatin1String("oneToOne")) { first = c.id; break; }
            QTimer::singleShot(std::chrono::seconds(2), this, [this, first] { emit openConversationRequested(first); });
        }
        m_client.fetchMessages(QString::fromLatin1(kActivityFeed));
        return;
    }

    // Only messages newer than what we had synced are news; the server also returns
    // conversations changed in other ways (read elsewhere, roster), possibly many we had
    // not loaded (the first load holds 100), and those must not notify.
    const qint64 newerThan = m_lastSyncMs;
    for (const auto &v : arr) {
        ConversationItem it;
        bool fromOther = false;
        if (!parseConversation(selfContext(), v.toObject(), it, fromOther)) continue;
        m_lastSyncMs = qMax(m_lastSyncMs, it.lastActivity);
        const bool reallyNew = it.lastActivity > newerThan;
        const bool watchingThis = it.id == m_currentConversationId && QGuiApplication::applicationState() == Qt::ApplicationActive;

        if (m_channelIds.contains(it.id)) {
            // Channels: no popup for every post (Teams only notifies mentions there).
            const ChannelItem *ch = m_channels.find(it.id);
            const bool changed = !ch || ch->lastActivity != it.lastActivity;
            const QJsonObject lastProps = v.toObject().value(QLatin1String("lastMessage")).toObject()
                                              .value(QLatin1String("properties")).toObject();
            if (changed && reallyNew && fromOther && !watchingThis && mentionsSelf(selfContext(), lastProps) && ch) {
                ConversationItem mention = it;
                mention.title = ch->teamName + QStringLiteral(" › ") + ch->name;
                notifyNewMessage(mention); // Teams notifies channel posts only when you are mentioned
            }
            m_channelPreviews.insert(it.id, it.preview);
            m_channels.updateActivity(it.id, it.lastActivity, it.unread && !watchingThis);
            if (changed && it.id == m_currentConversationId) m_client.fetchMessages(it.id);
            continue;
        }

        const ConversationItem *old = m_conversations.find(it.id);
        const bool newMessage = !old || old->lastMessageId != it.lastMessageId;
        if (old && (it.title == tr("Chat") || it.title == tr("Group chat")))
            it.title = old->title; // the last message is ours: keep the name we already know
        const bool open = it.id == m_currentConversationId;
        const bool watching = open && QGuiApplication::applicationState() == Qt::ApplicationActive;
        if (watching) it.unread = false;
        if (!newMessage && old && old->unread == it.unread && old->preview == it.preview) continue;

        if (!applyExclusions(it)) { m_conversations.remove(it.id); continue; }
        m_conversations.upsert(it);
        if (!newMessage) continue;
        if (open) m_client.fetchMessages(it.id);
        if (reallyNew && fromOther && !watching) notifyNewMessage(it);
    }
}

void Backend::handleMessages(const QString &conversationId, const QJsonArray &arr, bool older)
{
    if (conversationId == QLatin1String(kActivityFeed)) { handleActivity(arr); return; }
    const bool current = conversationId == m_currentConversationId;
    const bool channel = current ? currentIsChannel() : m_channelIds.contains(conversationId);

    qint64 oldestRaw = 0;
    QVector<MessageItem> items = parseMessages(selfContext(), arr, &oldestRaw);
    // Every page is kept as fetched (a channel's posts and replies side by side), newest or older.
    m_store->save(conversationId, items);
    if (current && !m_chatFilter.isEmpty()) runChatSearch(); // new or older messages to search
    if (!current) {
        // A page fetched for the search index only (no chat open on it): kept above.
        if (!m_indexQueue.isEmpty() && m_indexQueue.first() == conversationId) { m_indexQueue.removeFirst(); indexNext(); }
        return;
    }

    if (older || m_oldestLoadedMs == 0) {
        // No progress means the server ignored endTime: stop instead of looping.
        const bool progress = oldestRaw > 0 && (m_oldestLoadedMs == 0 || oldestRaw < m_oldestLoadedMs);
        if (progress) m_oldestLoadedMs = oldestRaw;
        m_hasMoreHistory = progress && arr.size() >= TeamsClient::kHistoryPageSize;
    }
    if (older) m_loadingOlder = false;
    emit historyChanged();

    // Channels: the conversation shows posts; replies go to their post's thread.
    if (channel) {
        QVector<MessageItem> posts;
        QSet<QString> touched;
        for (const auto &m : std::as_const(items)) {
            if (m.rootId.isEmpty() || m.rootId == m.id) { posts.push_back(m); continue; }
            auto &replies = m_replies[m.rootId];
            if (std::none_of(replies.cbegin(), replies.cend(), [&](const MessageItem &r) { return r.id == m.id; })) {
                replies.push_back(m);
                touched.insert(m.rootId);
            }
        }
        for (const QString &postId : std::as_const(touched)) {
            auto &replies = m_replies[postId];
            std::sort(replies.begin(), replies.end(), [](const MessageItem &a, const MessageItem &b) { return a.timestamp > b.timestamp; });
            m_messages.setReplyCount(postId, int(replies.size()));
            m_messages.setActivity(postId, replies.first().timestamp); // a new reply moves its post down
        }
        // Each post's activity (its newest reply), and Teams' order by it: the same order the
        // database gives (loadMessagesCache), so nothing moves when the live page comes in.
        for (auto &p : posts) {
            const QVector<MessageItem> replies = m_replies.value(p.id);
            p.replyCount = int(replies.size());
            p.activity = std::max(p.timestamp, replies.isEmpty() ? 0 : replies.first().timestamp);
        }
        std::stable_sort(posts.begin(), posts.end(), [](const MessageItem &a, const MessageItem &b) { return a.activity > b.activity; });
        items = posts;
        if (touched.contains(m_currentThreadId)) refreshThread();
    }

    if (older) m_messages.appendOlder(items);
    else if (m_awayFromNewest) { /* an older stretch is shown (jumpToMessage): the newest wait in the database */ }
    // The rows opened from the database are merged into, as later pages are, so a reader who has
    // scrolled up keeps the place (replacing them put the view back at the newest); only a page that
    // does not reach back to them (more came while away than a page holds) replaces them.
    else if (m_messages.items().isEmpty() || (m_messagesFromCache && !m_messages.reaches(items))) m_messages.setItems(items);
    else m_messages.merge(items);
    if (channel && !m_awayFromNewest) m_messages.keepActivityOrder();
    m_messagesFromCache = false;
    if (!m_searchQuery.isEmpty()) runSearch();

    if (m_hasMoreHistory && m_messages.rowCount() < kMinVisibleMessages && m_autoFillPages < kMaxAutoFillPages) {
        ++m_autoFillPages;
        loadOlder();
    }
    markCurrentRead();
}

void Backend::loadOlder()
{
    if (m_currentConversationId.isEmpty() || m_loadingOlder || !m_hasMoreHistory || m_jumping) return;
    // Not connected: the older messages the database has. Connected, the same while the conversation
    // is kept whole that far back.
    if (!m_listLoaded) { loadOlderFromStore(); return; }
    if (storeCoversOlder()) { loadOlderFromStore(true); return; }
    m_loadingOlder = true;
    emit historyChanged();
    m_client.fetchMessages(m_currentConversationId, m_oldestLoadedMs);
}

void Backend::openThread(const QString &postId)
{
    m_currentThreadId = postId;
    refreshThread();
    emit currentThreadChanged();
}

void Backend::closeThread()
{
    if (m_currentThreadId.isEmpty()) return;
    m_currentThreadId.clear();
    m_thread.setItems({});
    emit currentThreadChanged();
}

void Backend::refreshThread()
{
    if (m_currentThreadId.isEmpty()) return;
    // Newest first, the post itself last: shown bottom-to-top it reads post, then replies.
    QVector<MessageItem> items = m_replies.value(m_currentThreadId);
    const MessageItem *post = m_messages.find(m_currentThreadId);
    if (post) {
        items.push_back(*post);
    } else {
        // A post not loaded (a thread opened from a search hit, years back): from the database.
        const QVector<MessageItem> stored = m_store->thread(m_currentConversationId, m_currentThreadId); // oldest first
        items.clear();
        for (auto it = stored.crbegin(); it != stored.crend(); ++it)
            if (it->id != m_currentThreadId) items << *it;
        for (const auto &m : stored)
            if (m.id == m_currentThreadId) { items << m; break; }
    }
    m_thread.setItems(items);
}

void Backend::sendReply(const QString &text)
{
    if (m_currentConversationId.isEmpty() || m_currentThreadId.isEmpty() || text.trimmed().isEmpty()) return;
    QJsonObject properties;
    const QString quote = takeQuote(true, &properties);
    m_client.sendMessage(m_currentConversationId, quote + textToHtml(text), m_selfDisplayName, m_currentThreadId, properties);
}

void Backend::markCurrentRead()
{
    if (m_awayFromNewest) return; // the view's newest row is not the chat's newest message
    if (QGuiApplication::applicationState() != Qt::ApplicationActive) return;
    // The chat is in front: its Activity entries (mentions, replies, reactions in it) are seen too,
    // however it was opened (a notification, the chat list).
    if (!m_currentConversationId.isEmpty())
        markActivityItemsRead([this](const ActivityItem &it) { return it.threadId == m_currentConversationId; });
    if (!isUnread(m_currentConversationId) || m_messages.items().isEmpty()) return;
    const MessageItem &newest = m_messages.items().first();
    m_client.markRead(m_currentConversationId, newest.id, newest.clientMessageId);
    m_conversations.setUnread(m_currentConversationId, false);
    if (const ChannelItem *ch = m_channels.find(m_currentConversationId))
        m_channels.updateActivity(ch->id, ch->lastActivity, false);
}

void Backend::scheduleSync()
{
    if (m_state != State::Connected) return;
    // Quick while the user is looking, sparing in the background.
    const bool active = QGuiApplication::applicationState() == Qt::ApplicationActive;
    // With Trouter pushing changes, polling is only a safety net.
    const bool pushed = m_trouter.isConnected();
    const int secs = pushed ? (active ? kSyncActivePushedSecs : kSyncBackgroundPushedSecs)
                            : (active ? kSyncActiveSecs : kSyncBackgroundSecs);
    m_syncTimer.start(std::chrono::seconds(secs));
}

void Backend::sync()
{
    if (m_state != State::Connected) return;
    // A second of overlap: the server compares with its own clock and ms precision.
    m_client.fetchConversations(qMax<qint64>(m_lastSyncMs - 1000, 1));
    // Reactions and edits do not change the conversation list: refresh the open
    // conversation every few ticks while the user looks at it.
    if (++m_syncTicks % 3 == 0 && !m_currentConversationId.isEmpty() && !currentChatRemoved()
        && QGuiApplication::applicationState() == Qt::ApplicationActive)
    {
        m_client.fetchMessages(m_currentConversationId);
        if (!currentIsChannel()) m_client.fetchReadHorizons(m_currentConversationId);
    }
    scheduleSync();
}

void Backend::notifyNewMessage(const ConversationItem &conv)
{
    const bool mention = conv.title.contains(QStringLiteral(" › ")); // channel mention (see handleConversations)
    if (conv.muted || doNotDisturb()) { qInfo() << "notify: skipped (muted or do not disturb)" << conv.title; return; }
    qInfo() << "notify:" << (mention ? "mention" : "message") << "from" << conv.title;
    m_notifier.message(conv.title, conv.preview, conv.id, mention, notificationPicture(!conv.peerMri.isEmpty() ? conv.peerMri : conv.lastFromMri));
}

void Backend::loadPeople()
{
    m_oauth.accessToken(QStringLiteral("https://chatsvcagg.teams.microsoft.com"),
                        [this](const QString &token) { m_client.fetchChatsAndTeams(token); });
}

void Backend::loadCustomEmoji()
{
    m_oauth.accessToken(QStringLiteral("https://chatsvcagg.teams.microsoft.com"),
                        [this](const QString &token) { m_client.fetchCustomEmoji(token); });
}

void Backend::handleChatsAndTeams(const QJsonObject &summary)
{
    const QString self = selfMri();
    QStringList unknown;
    for (const auto &v : summary.value(QLatin1String("chats")).toArray()) {
        const QJsonObject chat = v.toObject();
        QStringList others;
        for (const auto &m : chat.value(QLatin1String("members")).toArray()) {
            const QString mri = m.toObject().value(QLatin1String("mri")).toString();
            if (mri.isEmpty() || mri == self) continue;
            others << mri;
            if (!m_people.contains(mri) && !unknown.contains(mri)) unknown << mri;
        }
        m_chatMembers.insert(chat.value(QLatin1String("id")).toString(), others);
    }
    parseTeams(summary.value(QLatin1String("teams")).toArray());
    // A channel opened from the cache before its team was known (an older state.json): its roster now.
    fetchTeamMembers();
    // Presence from here on, whether or not names still have to be fetched: a failed
    // profiles request (seen: HTTP 500 from Microsoft) must not leave the status dot empty.
    startPresencePolling();
    if (unknown.isEmpty()) { applyMemberTitles(); return; }

    // purple-teams sends up to 900 per request; smaller batches give names sooner.
    constexpr int kBatch = 200;
    m_oauth.accessToken(QStringLiteral("https://api.spaces.skype.com"), [this, unknown](const QString &token) {
        for (int i = 0; i < unknown.size(); i += kBatch)
            m_client.fetchProfiles(unknown.mid(i, kBatch), token);
    });
}

void Backend::handleProfiles(const QJsonArray &profiles)
{
    for (const auto &v : profiles) {
        const QJsonObject p = v.toObject();
        const QString mri = p.value(QLatin1String("mri")).toString();
        if (mri.isEmpty()) continue;
        QString email = p.value(QLatin1String("email")).toString();
        if (email.isEmpty()) email = p.value(QLatin1String("userPrincipalName")).toString();
        m_people.insert(mri, {p.value(QLatin1String("displayName")).toString(), p.value(QLatin1String("givenName")).toString(), email,
                              p.value(QLatin1String("jobTitle")).toString(), p.value(QLatin1String("department")).toString()});
    }
    qInfo() << "people:" << m_people.size() << "names for" << m_chatMembers.size() << "chats";
    applyMemberTitles();
    emit currentMembersChanged(); // names for the @mention list
    m_cacheSaveTimer.start();
    startPresencePolling(); // the new names are polled right away
}

void Backend::startPresencePolling()
{
    pollPresence();
    if (!m_presenceTimer.isActive()) m_presenceTimer.start();
}

void Backend::applyMemberTitles()
{
    for (auto it = m_chatMembers.cbegin(); it != m_chatMembers.cend(); ++it) {
        const ConversationItem *conv = m_conversations.find(it.key());
        if (!conv || conv->hasTopic) continue;
        if (conv->type == QLatin1String("oneToOne")) m_conversations.setPeer(it.key(), it.value().value(0));
        const QString title = titleFromMembers(selfContext(), it.key(), conv->type == QLatin1String("oneToOne"));
        if (title.isEmpty()) continue;
        m_conversations.setTitle(it.key(), title);
        if (it.key() == m_currentConversationId && title != m_currentConversationTitle) {
            m_currentConversationTitle = title;
            emit currentConversationChanged();
        }
    }
}

void Backend::parseTeams(const QJsonArray &teams)
{
    const QVector<ChannelItem> items = parseChannels(teams);
    QSet<QString> ids;
    for (const ChannelItem &c : items) ids.insert(c.id);
    m_channelIds = ids;
    m_channels.setItems(items);
    // Channels also come with the conversation list: they belong in the Team view, unless chosen to
    // show among the chats too.
    for (const QString &id : ids) m_conversations.remove(id);
    syncChannelsInChats();
}

bool Backend::isUnread(const QString &id) const
{
    if (const ChannelItem *ch = m_channels.find(id)) return ch->unread;
    const ConversationItem *conv = m_conversations.find(id);
    return conv && conv->unread;
}

void Backend::loadCalendarWeek(int weekOffset)
{
    m_calendarWeekOffset = weekOffset;
    const QDate today = QDate::currentDate();
    const QDate monday = today.addDays(1 - today.dayOfWeek()).addDays(7 * weekOffset);
    m_calendarFrom = QDateTime(monday, QTime(0, 0));
    const QDateTime to = m_calendarFrom.addDays(7);
    m_calendarTitle = QLocale().toString(monday, QStringLiteral("d MMM")) + QStringLiteral(" – ")
        + QLocale().toString(monday.addDays(6), QStringLiteral("d MMM yyyy"));
    emit calendarChanged();
    m_oauth.accessToken(QStringLiteral("https://api.spaces.skype.com"),
                        [this, to](const QString &token) { m_client.fetchCalendar(m_calendarFrom, to, token); });
}

void Backend::handleCalendar(const QJsonArray &events)
{
    const QVector<CalendarEvent> items = parseCalendar(events);
    m_calendar.setItems(items);
    if (m_calendarWeekOffset == 0) scheduleReminders(items);
}

void Backend::toggleReaction(const QString &messageId, const QString &key)
{
    if (m_currentConversationId.isEmpty()) return;
    const MessageItem *m = m_messages.find(messageId);
    if (!m) m = m_thread.find(messageId);
    if (!m) return;

    // Update the screen right away; a failed request reloads the real state.
    QVariantList reactions = m->reactions;
    bool add = true;
    for (int i = 0; i < reactions.size(); ++i) {
        QVariantMap r = reactions[i].toMap();
        if (r.value(QStringLiteral("key")).toString() != key) continue;
        if (r.value(QStringLiteral("mine")).toBool()) {
            add = false;
            const int count = r.value(QStringLiteral("count")).toInt() - 1;
            if (count <= 0) { reactions.removeAt(i); }
            else {
                r[QStringLiteral("count")] = count;
                r[QStringLiteral("mine")] = false;
                QStringList names = r.value(QStringLiteral("names")).toString().split(QStringLiteral(", "));
                names.removeAll(youLabel());
                r[QStringLiteral("names")] = names.join(QStringLiteral(", "));
                reactions[i] = r;
            }
        } else {
            r[QStringLiteral("count")] = r.value(QStringLiteral("count")).toInt() + 1;
            r[QStringLiteral("mine")] = true;
            r[QStringLiteral("names")] = youLabel() + QStringLiteral(", ") + r.value(QStringLiteral("names")).toString();
            reactions[i] = r;
        }
        break;
    }
    if (add && std::none_of(reactions.cbegin(), reactions.cend(),
                            [&](const QVariant &r) { return r.toMap().value(QStringLiteral("key")).toString() == key; }))
        reactions << QVariantMap{{QStringLiteral("key"), key}, {QStringLiteral("emoji"), emojiForKey(key)},
                                 {QStringLiteral("count"), 1}, {QStringLiteral("mine"), true}, {QStringLiteral("names"), youLabel()}};

    m_messages.setReactions(messageId, reactions);
    m_thread.setReactions(messageId, reactions);
    m_client.setReaction(m_currentConversationId, messageId, key, add);
}

void Backend::pollPresence()
{
    if (m_state != State::Connected) return;
    QStringList mris;
    for (auto it = m_people.cbegin(); it != m_people.cend(); ++it)
        if (it.key().startsWith(QLatin1String("8:"))) mris << it.key(); // not phone numbers ("4:")
    mris << selfMri(); // own status, for the status menu
    // purple-teams batches 650 per request.
    m_oauth.accessToken(QStringLiteral("https://presence.teams.microsoft.com"), [this, mris](const QString &token) {
        for (int i = 0; i < mris.size(); i += 650) m_client.fetchPresence(mris.mid(i, 650), token);
    });
}

void Backend::editMessage(const QString &messageId, const QString &text)
{
    if (m_currentConversationId.isEmpty() || text.trimmed().isEmpty()) return;
    m_client.editMessage(m_currentConversationId, messageId, textToHtml(text));
}

void Backend::deleteMessage(const QString &messageId)
{
    if (m_currentConversationId.isEmpty()) return;
    m_client.deleteMessage(m_currentConversationId, messageId);
}

void Backend::userTyping()
{
    if (m_currentConversationId.isEmpty()) return;
    constexpr qint64 kTypingEveryMs = 5000;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - m_lastTypingSent.value(m_currentConversationId) < kTypingEveryMs) return;
    m_lastTypingSent.insert(m_currentConversationId, now);
    m_client.sendTyping(m_currentConversationId);
}

void Backend::searchPeople(const QString &text)
{
    if (text.trimmed().isEmpty()) {
        m_peopleResults.clear();
        emit peopleResultsChanged();
        return;
    }
    const QString query = text.trimmed();
    m_oauth.accessToken(QStringLiteral("https://api.spaces.skype.com"),
                        [this, query](const QString &token) { m_client.searchUsers(query, token); });
}

void Backend::startChatWith(const QString &mri, const QString &name)
{
    // An existing one-to-one chat with this person: just open it.
    for (auto it = m_chatMembers.cbegin(); it != m_chatMembers.cend(); ++it) {
        const ConversationItem *conv = m_conversations.find(it.key());
        if (conv && conv->type == QLatin1String("oneToOne") && it.value() == QStringList{mri}) {
            selectConversation(it.key());
            emit openConversationRequested(it.key());
            return;
        }
    }
    m_pendingChatTitle = name;
    m_client.createChat({mri}, selfMri(), true);
}

void Backend::handlePresence(const QJsonArray &list)
{
    // purple-teams: teams_got_contact_statuses(): [{mri, presence: {availability, activity, ...}}]
    bool changed = false;
    bool selfSeen = false;
    for (const auto &v : list) {
        const QJsonObject o = v.toObject();
        const QString mri = o.value(QLatin1String("mri")).toString();
        const QString availability = o.value(QLatin1String("presence")).toObject().value(QLatin1String("availability")).toString();
        if (mri == selfMri()) {
            // Own state: logged whole (no secrets in it) while the start-up value is being understood.
            selfSeen = true;
            qInfo() << "own presence:" << QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)).left(400);
        }
        if (mri.isEmpty() || availability.isEmpty() || m_presence.value(mri) == availability) continue;
        m_presence.insert(mri, availability);
        changed = true;
    }
    if (!selfSeen && !list.isEmpty()) qInfo() << "own presence: not in the answer (" << list.size() << "entries)";
    if (changed) {
        ++m_presenceRevision;
        emit presenceChanged();
        m_cacheSaveTimer.start(); // kept for the next start-up
    }
}

void Backend::handleEvent(const QJsonObject &event)
{
    // purple-teams: teams_process_event_message()
    const QString type = event.value(QLatin1String("resourceType")).toString();
    const QJsonObject resource = event.value(QLatin1String("resource")).toObject();
    // ".../conversations/<id>" -> "<id>"
    const QString conversationId = resource.value(QLatin1String("conversationLink")).toString().section(QLatin1Char('/'), -1)
                                       .section(QLatin1Char(';'), 0, 0);

    if (type == QLatin1String("NewMessage") && conversationId == QLatin1String(kActivityFeed)) {
        m_client.fetchMessages(QString::fromLatin1(kActivityFeed));
        return;
    }
    if (type == QLatin1String("NewMessage")) {
        const QString messageType = resource.value(QLatin1String("messagetype")).toString();
        if (messageType == QLatin1String("Control/Typing") || messageType == QLatin1String("Control/ClearTyping")) {
            if (conversationId != m_currentConversationId || isSelf(selfContext(), resource.value(QLatin1String("from")).toString())) return;
            if (messageType == QLatin1String("Control/ClearTyping")) {
                m_typingExpire.stop();
                m_typingText.clear();
            } else {
                const ConversationItem *conv = m_conversations.find(conversationId);
                const bool oneToOne = conv && conv->type == QLatin1String("oneToOne");
                const QString who = typingName(selfContext(), resource, oneToOne ? m_currentConversationTitle : QString());
                m_typingText = tr("%1 is typing...").arg(who.isEmpty() ? tr("Someone") : who);
                m_typingExpire.start();
            }
            emit typingChanged();
            return;
        }
        // A real message: whoever was typing has sent it.
        if (conversationId == m_currentConversationId && !m_typingText.isEmpty()) {
            m_typingExpire.stop();
            m_typingText.clear();
            emit typingChanged();
        }
        m_eventSync.start();
    } else if (type == QLatin1String("MessageUpdate") || type == QLatin1String("ConversationUpdate")
               || type == QLatin1String("ThreadUpdate")) {
        // Edits, deletions, reactions, renames: refresh what is shown.
        if (conversationId == m_currentConversationId) {
            m_client.fetchMessages(conversationId);
            if (!currentIsChannel()) m_client.fetchReadHorizons(conversationId); // someone read the chat
        }
        m_eventSync.start();
    }
}

bool Backend::clipboardHasImage() const
{
    const QMimeData *mime = QGuiApplication::clipboard()->mimeData();
    return mime && mime->hasImage();
}

void Backend::sendFile(const QUrl &file, bool inThread)
{
    if (m_currentConversationId.isEmpty()) return;
    // The destination is fixed now: switching chat before the upload starts must not move the file.
    m_fileQueue.append({file, m_currentConversationId, inThread ? m_currentThreadId : QString()});
    startNextFile();
}

void Backend::startNextFile()
{
    // One upload at a time (the uploader takes one); the next starts when this one is done.
    if (m_fileSending || m_fileQueue.isEmpty()) return;
    const QueuedFile next = m_fileQueue.takeFirst();
    m_uploadConversation = next.conversationId;
    m_uploadReplyTo = next.replyTo;
    const ChannelItem *channel = m_channels.find(next.conversationId);
    const QString groupId = channel ? channel->groupId : QString();
    const QString channelId = channel ? channel->id : QString();
    if (channel && groupId.isEmpty()) {
        setError(tr("Unknown team for this channel: cannot upload the file."));
        startNextFile();
        return;
    }
    const QString path = next.file.toLocalFile();
    m_fileSending = true;
    m_uploadProgress = 0;
    emit uploadingChanged();
    m_oauth.accessToken(QStringLiteral("https://graph.microsoft.com"), [this, path, groupId, channelId](const QString &token) {
        m_files.upload(path, token, groupId, channelId);
        emit uploadingChanged();
    });
}

QVariantList Backend::mediaDevices(const QString &kind) const
{
    MediaDevices::Kind k;
    if (!MediaDevices::kindFromName(kind, &k)) return {};
    QVariantList list{QVariantMap{{QStringLiteral("id"), QString()}, {QStringLiteral("name"), tr("System default")}}};
    const QList<MediaDevices::Device> devices = k == MediaDevices::Kind::AudioInput ? MediaDevices::audioInputs()
        : k == MediaDevices::Kind::AudioOutput ? MediaDevices::audioOutputs() : MediaDevices::cameras();
    for (const MediaDevices::Device &d : devices) list << QVariantMap{{QStringLiteral("id"), d.id}, {QStringLiteral("name"), d.name}};
    return list;
}

QString Backend::selectedDevice(const QString &kind) const
{
    MediaDevices::Kind k;
    return MediaDevices::kindFromName(kind, &k) ? MediaDevices::selected(k) : QString();
}

void Backend::selectDevice(const QString &kind, const QString &id)
{
    MediaDevices::Kind k;
    if (MediaDevices::kindFromName(kind, &k)) MediaDevices::select(k, id);
}

void Backend::sendAttachments(const QVariantList &urls, bool inThread)
{
    for (const QVariant &v : urls) {
        const QUrl url = v.toUrl();
        if (url.isLocalFile()) sendFile(url, inThread);
    }
}

QUrl Backend::stageClipboardImage()
{
    const QImage image = QGuiApplication::clipboard()->image();
    if (image.isNull()) return {};
    // A file of its own, so it shows up as an attachment like any other until it is sent.
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/pasted");
    QDir().mkpath(dir);
    for (const QFileInfo &old : QDir(dir).entryInfoList(QDir::Files)) // earlier pastes, a day old or more
        if (old.lastModified().daysTo(QDateTime::currentDateTime()) >= 1) QFile::remove(old.filePath());
    const QString path = dir + QLatin1Char('/') + QStringLiteral("image-%1.png").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz")));
    return image.save(path, "PNG") ? QUrl::fromLocalFile(path) : QUrl();
}

void Backend::startNativeVideoCall()
{
    m_cameraWhenConnected = true;
    startNativeCall();
}

QString Backend::askAgent(const QString &command)
{
    if (m_currentConversationId.isEmpty()) return tr("Open a chat first");
    return Agent::start(command, {m_currentConversationId, m_currentConversationTitle, m_currentThreadId, storePath()});
}

void Backend::joinMeeting(const QString &joinUrl)
{
    // https://teams.microsoft.com/l/meetup-join/19%3ameeting_...%40thread.v2/0?context={"Tid":...,"Oid":...}
    const QUrl url(joinUrl);
    const QStringList parts = url.path(QUrl::FullyDecoded).split(QLatin1Char('/'), Qt::SkipEmptyParts);
    const int at = parts.indexOf(QStringLiteral("meetup-join"));
    const QString thread = at >= 0 ? parts.value(at + 1) : QString();
    const QJsonObject context = QJsonDocument::fromJson(QUrlQuery(url).queryItemValue(QStringLiteral("context"), QUrl::FullyDecoded).toUtf8()).object();
    const QString tenant = context.value(QLatin1String("Tid")).toString(), organizer = context.value(QLatin1String("Oid")).toString();
    if (!thread.startsWith(QLatin1String("19:")) || tenant.isEmpty() || organizer.isEmpty()) {
        setError(tr("Meeting link not recognized."));
        return;
    }
    if (m_trouter.surl().isEmpty()) { setError(tr("Push channel not connected: try again in a few seconds.")); return; }
    if (m_nativeCall.isActive()) { setError(tr("A call is already in progress.")); return; }
    QString subject;
    for (const CalendarEvent &ev : m_calendar.items()) if (ev.joinUrl == joinUrl) { subject = ev.subject; break; }
    m_nativeCall.joinMeeting({m_client.tokens().skypeToken, selfMri(), m_selfDisplayName, m_trouter.endpointId(), m_trouter.surl()},
                             thread, tenant, organizer, subject);
}

void Backend::presenceToken(std::function<void(const QString &)> cb)
{
    m_oauth.accessToken(QStringLiteral("https://presence.teams.microsoft.com"), std::move(cb));
}

void Backend::updateActivity()
{
    // Active unless the desktop has been idle for a while (then Teams shows "Away").
    const bool active = !m_systemIdle;
    if (active == m_reportedActive || m_state != State::Connected) return;
    m_reportedActive = active;
    m_trouter.sendActivity(active);
    presenceToken([this, active](const QString &token) { m_client.reportActivity(m_trouter.endpointId(), active, token); });
    // The status shown comes from polling, which runs once a minute: look at our own again
    // soon, once the server has applied the report and once more in case it was slow.
    qInfo() << "activity:" << (active ? "active again" : "idle for a while, reported inactive");
    for (const auto delay : {std::chrono::milliseconds(2000), std::chrono::milliseconds(8000)})
        QTimer::singleShot(delay, this, &Backend::pollOwnPresence);
}

void Backend::pollOwnPresence()
{
    if (m_state != State::Connected) return;
    m_oauth.accessToken(QStringLiteral("https://presence.teams.microsoft.com"),
                        [this](const QString &token) { m_client.fetchPresence({selfMri()}, token); });
}

void Backend::setMyAvailability(const QString &availability)
{
    static const QStringList allowed{QStringLiteral("Available"), QStringLiteral("Busy"), QStringLiteral("DoNotDisturb"),
                                     QStringLiteral("BeRightBack"), QStringLiteral("Away"), QStringLiteral("Offline")};
    if (!allowed.contains(availability)) return;
    qInfo().noquote() << "status: asking for" << availability;
    // Shown at once, as Teams does; read back from the service as soon as it took it, which also
    // puts the real one back if it did not (onClientError "status").
    if (m_presence.value(selfMri()) != availability) {
        m_presence.insert(selfMri(), availability);
        ++m_presenceRevision;
        emit presenceChanged();
        m_cacheSaveTimer.start();
    }
    presenceToken([this, availability](const QString &token) {
        m_client.forceAvailability(availability, token, [this] { pollPresence(); });
    });
}

void Backend::setStatusMessage(const QString &message)
{
    presenceToken([this, message](const QString &token) { m_client.publishNote(message.trimmed(), token); });
}

namespace {
// "report.xlsx" -> "report (1).xlsx" while the name is taken.
QString freeDownloadPath(const QString &fileName)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    QDir().mkpath(dir);
    return uniqueFilePath(dir, fileName);
}
}

QString Backend::notificationPicture(const QString &mri)
{
    const QString local = m_avatars.urlFor(mri);
    return local.isEmpty() ? QString() : QUrl(local).toLocalFile();
}

void Backend::notifyDownloaded(const QString &path)
{
    m_notifier.download(path);
}

void Backend::openDownload(const QString &path, bool folder)
{
    // Only a file that is in the Downloads folder: the path comes back from a card's button.
    const QFileInfo file(path);
    const QString downloads = QFileInfo(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)).canonicalFilePath();
    const QString canonical = file.canonicalFilePath();
    if (downloads.isEmpty() || canonical.isEmpty() || !file.isFile() || !canonical.startsWith(downloads + QLatin1Char('/'))) {
        qInfo() << "download card: not a file in the Downloads folder, ignored";
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(folder ? QFileInfo(canonical).absolutePath() : canonical));
}

bool Backend::actOn(const QStringList &request)
{
    using StartRequest::valueOf;
    if (const QString chat = valueOf(request, QStringLiteral("open-chat")); !chat.isEmpty()) {
        emit openConversationRequested(chat);
        return true;
    }
    if (const QString entry = valueOf(request, QStringLiteral("open-activity")); !entry.isEmpty()) {
        const auto found = std::find_if(m_allActivity.cbegin(), m_allActivity.cend(), [&entry](const ActivityItem &it) { return it.id == entry; });
        if (found != m_allActivity.cend() && !found->threadId.isEmpty()) emit openConversationRequested(found->threadId); // the window on the chat
        openActivityItem(entry); // at the message, and read in the Activity tab too
        return true;
    }
    const QString answer = valueOf(request, QStringLiteral("answer-call")), decline = valueOf(request, QStringLiteral("decline-call"));
    if (!answer.isEmpty() || !decline.isEmpty()) {
        // Only the call that rings now: a card left from an earlier call does nothing.
        if (!m_nativeCall.isIncoming() || m_nativeCall.callId() != (answer.isEmpty() ? decline : answer)) {
            qInfo() << "call card: not the ringing call, ignored";
            return false;
        }
        if (!answer.isEmpty()) {
            acceptNativeCall();
            return true;
        }
        rejectNativeCall();
        return false;
    }
    if (const QString file = valueOf(request, QStringLiteral("open-download")); !file.isEmpty()) {
        openDownload(file, false);
        return false;
    }
    if (const QString file = valueOf(request, QStringLiteral("show-download")); !file.isEmpty()) {
        openDownload(file, true);
        return false;
    }
    const QString join = valueOf(request, QStringLiteral("join-meeting")), chat = valueOf(request, QStringLiteral("open-meeting-chat"));
    if (!join.isEmpty() || !chat.isEmpty()) {
        const QString id = join.isEmpty() ? chat : join;
        const auto &events = m_calendar.items();
        const auto found = std::find_if(events.cbegin(), events.cend(), [&id](const CalendarEvent &ev) { return ev.id == id; });
        if (found == events.cend()) {
            qInfo() << "reminder card: the meeting is not in the calendar, the window only";
            return true;
        }
        if (!join.isEmpty() && !found->joinUrl.isEmpty()) {
            joinMeeting(found->joinUrl);
        } else if (!chat.isEmpty() && !found->chatId.isEmpty()) {
            selectConversation(found->chatId, found->subject);
            emit openConversationRequested(found->chatId);
        }
        return true;
    }
    return true; // a plain start: the window
}

void Backend::downloadFile(const QVariantMap &file)
{
    const QString link = file.value(QStringLiteral("shareUrl")).toString();
    if (!link.startsWith(QLatin1String("https://"))) { setError(tr("This file has no downloadable link.")); return; }
    const QString name = file.value(QStringLiteral("name")).toString();
    // Graph "access shared items": shares/u!<base64url of the link, no padding>/driveItem/content
    const QString shareId = QStringLiteral("u!") + QString::fromLatin1(link.toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
    m_downloading = true;
    emit downloadingChanged();
    m_oauth.accessToken(QStringLiteral("https://graph.microsoft.com"), [this, shareId, name](const QString &token) {
        QNetworkRequest req(QUrl(QStringLiteral("https://graph.microsoft.com/v1.0/shares/%1/driveItem/content").arg(shareId)));
        req.setRawHeader("Authorization", "Bearer " + token.toUtf8());
        // Graph answers with a redirect to a pre-authorized download URL: follow it ourselves,
        // without sending the token there.
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        QNetworkReply *reply = m_downloads.get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply, name] {
            reply->deleteLater();
            const QUrl location = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
            const auto save = [this, name](QNetworkReply *r) {
                m_downloading = false;
                emit downloadingChanged();
                if (r->error() != QNetworkReply::NoError) {
                    setError(tr("Download failed: %1").arg(r->errorString()));
                    return;
                }
                const QString path = freeDownloadPath(name);
                QFile out(path);
                if (!out.open(QIODevice::WriteOnly)) { setError(tr("Cannot write %1").arg(path)); return; }
                out.write(r->readAll());
                out.close();
                notifyDownloaded(path);
            };
            if (location.isValid() && location.scheme() == QLatin1String("https")) {
                QNetworkReply *content = m_downloads.get(QNetworkRequest(location));
                connect(content, &QNetworkReply::finished, this, [content, save] { content->deleteLater(); save(content); });
            } else {
                save(reply);
            }
        });
    });
}

void Backend::saveImage(const QString &remoteUrl)
{
    const QString local = m_media.urlFor(remoteUrl);
    if (local.isEmpty()) { setError(tr("Picture not downloaded yet.")); return; }
    const QString source = QUrl(local).toLocalFile();
    // Cached files have no extension: take it from the image itself.
    const QString format = QString::fromLatin1(QImageReader::imageFormat(source));
    const QString path = freeDownloadPath(QStringLiteral("image.") + (format.isEmpty() ? QStringLiteral("png") : format));
    if (!QFile::copy(source, path)) { setError(tr("Cannot save the picture.")); return; }
    notifyDownloaded(path);
}

void Backend::startNativeTestCall()
{
    m_nativeCall.startTestCall({m_client.tokens().skypeToken, selfMri(), m_selfDisplayName, m_trouter.endpointId(), m_trouter.surl()});
}

bool Backend::canNativeCall() const
{
    // One-to-one and group chats (not channels): everyone else in the chat gets called.
    const ConversationItem *conv = m_conversations.find(m_currentConversationId);
    return conv && !m_channelIds.contains(conv->id) && !m_chatMembers.value(conv->id).isEmpty();
}

void Backend::setVideoSinks(QObject *remote, QObject *local, QObject *share)
{
    m_nativeCall.setVideoSinks(qobject_cast<QVideoSink *>(remote), qobject_cast<QVideoSink *>(local), qobject_cast<QVideoSink *>(share));
}

void Backend::setCameraEnabled(bool on)
{
    if (on && !m_nativeCall.mediaConnected()) { setError(tr("The camera turns on once the call is connected.")); return; }
    m_nativeCall.setCameraEnabled(on);
}

void Backend::startScreenShare()
{
    if (!m_nativeCall.isActive() || sharingOn()) return;
    if (!m_nativeCall.mediaConnected()) { setError(tr("Sharing starts once the call is connected.")); return; }
    m_screenCast.start();
    emit nativeCallChanged();
}

void Backend::stopScreenShare()
{
    // The share comes off the call before the portal ends its stream: the other way round, the
    // stream's end ("target not found") reached a share still in the call and ended the call.
    m_nativeCall.stopScreenShare();
    m_screenCast.stop();
    emit nativeCallChanged();
}

QString Backend::callChatId() const
{
    if (!m_nativeCall.isActive()) return {};
    if (!m_nativeCall.threadId().isEmpty()) return m_nativeCall.threadId();
    return oneToOneChatWith(m_chatMembers, [this](const QString &id) {
        const ConversationItem *c = m_conversations.find(id);
        return c && c->type == QLatin1String("oneToOne");
    }, m_nativeCall.peerMri());
}

void Backend::startNativeCall()
{
    const ConversationItem *conv = m_conversations.find(m_currentConversationId);
    const QStringList members = conv ? m_chatMembers.value(conv->id) : QStringList();
    if (members.isEmpty()) { setError(tr("Open a chat with people to call them.")); return; }
    m_nativeCall.startCall({m_client.tokens().skypeToken, selfMri(), m_selfDisplayName, m_trouter.endpointId(), m_trouter.surl()},
                           members, conv->id, conv->title);
}

QVariantList Backend::currentMembers() const
{
    QVariantList list;
    const ChannelItem *channel = m_channels.find(m_currentConversationId);
    const QStringList mris = channel ? m_teamMembers.value(channel->teamId) : m_chatMembers.value(m_currentConversationId);
    for (const QString &mri : mris) {
        const QString name = m_people.value(mri).displayName;
        if (!name.isEmpty()) list << QVariantMap{{QStringLiteral("mri"), mri}, {QStringLiteral("name"), Demo::name(name)}};
    }
    // A team's roster is long and in no order: by name.
    if (channel)
        std::sort(list.begin(), list.end(), [](const QVariant &a, const QVariant &b) {
            return QString::localeAwareCompare(a.toMap().value(QStringLiteral("name")).toString(), b.toMap().value(QStringLiteral("name")).toString()) < 0;
        });
    return list;
}

void Backend::fetchTeamMembers()
{
    const ChannelItem *channel = m_channels.find(m_currentConversationId);
    if (!channel || channel->teamId.isEmpty() || m_teamMembersAsked.contains(channel->teamId)) return;
    m_teamMembersAsked.insert(channel->teamId);
    m_client.fetchThreadMembers(channel->teamId);
}

void Backend::handleThreadMembers(const QString &teamId, const QJsonObject &response)
{
    const QStringList mris = ChatParser::threadMemberMris(response, selfMri());
    // The first page of 100 only; the other keys show whether the service says there are more.
    qInfo().noquote() << "team roster:" << mris.size() << "people, keys" << response.keys().join(QLatin1Char(','));
    m_teamMembers.insert(teamId, mris);
    QStringList unknown;
    for (const QString &mri : mris)
        if (!m_people.contains(mri)) unknown << mri;
    if (!unknown.isEmpty())
        m_oauth.accessToken(QStringLiteral("https://api.spaces.skype.com"),
                            [this, unknown](const QString &token) { m_client.fetchProfiles(unknown, token); });
    emit currentMembersChanged();
}

void Backend::sendMessageWithMentions(const QString &text, const QVariantList &mentions, bool inThread)
{
    if (m_currentConversationId.isEmpty() || text.trimmed().isEmpty()) return;
    if (inThread && m_currentThreadId.isEmpty()) return;
    QJsonObject properties;
    const QString html = mentionsHtml(text, mentions, &properties);
    m_client.sendMessage(m_currentConversationId, takeQuote(inThread, &properties) + html, m_selfDisplayName,
                         inThread ? m_currentThreadId : QString(), properties);
}

int Backend::sendWithPictures(const QString &text, const QVariantList &mentions, const QVariantList &pictures, bool inThread)
{
    if (m_currentConversationId.isEmpty() || (inThread && m_currentThreadId.isEmpty())) return 0;
    QStringList files;
    for (const QVariant &v : pictures)
        if (v.toUrl().isLocalFile()) files << v.toUrl().toLocalFile();
    auto *sender = new PictureMessage(&m_client, files, this);
    if (const QString problem = sender->prepare(); !problem.isEmpty()) {
        delete sender;
        setError(problem);
        return 0;
    }
    PictureMessage::Message message;
    message.conversationId = m_currentConversationId;
    message.replyToId = inThread ? m_currentThreadId : QString();
    message.displayName = m_selfDisplayName;
    // The quote goes with this message; it comes back above the box if nothing is sent.
    const PendingQuote quote = inThread ? m_threadQuote : m_quote;
    message.bodyHtml = takeQuote(inThread, &message.properties);
    if (!text.trimmed().isEmpty()) message.bodyHtml += mentions.isEmpty() ? textToHtml(text) : mentionsHtml(text, mentions, &message.properties);
    sender->setMessage(message);
    const int id = ++m_lastPictureMessage;
    connect(sender, &PictureMessage::finished, this, [this, sender, id, quote, message, inThread](bool sent, const QString &error) {
        sender->deleteLater();
        if (!sent) {
            if (!error.isEmpty()) setError(error);
            PendingQuote &now = inThread ? m_threadQuote : m_quote;
            const bool samePlace = message.conversationId == m_currentConversationId && (!inThread || message.replyToId == m_currentThreadId);
            if (!quote.isEmpty() && now.isEmpty() && samePlace) {
                now = quote;
                if (inThread) emit threadQuoteChanged();
                else emit quoteChanged();
            }
        }
        emit picturesMessageDone(id, sent);
    });
    // Started from the event loop, so picturesMessageDone never comes before the caller has the number.
    QMetaObject::invokeMethod(sender, &PictureMessage::start, Qt::QueuedConnection);
    return id;
}

QString Backend::mentionsHtml(const QString &text, const QVariantList &mentions, QJsonObject *properties) const
{
    // The Markdown of any message, the mentions as Teams writes them; properties.mentions is a JSON string.
    QJsonArray mentionList;
    const QString html = textToHtmlWithMentions(text, mentions, &mentionList);
    if (!mentionList.isEmpty())
        properties->insert(QStringLiteral("mentions"), QString::fromUtf8(QJsonDocument(mentionList).toJson(QJsonDocument::Compact)));
    return html;
}

void Backend::handleActivity(const QJsonArray &arr)
{
    const QVector<ActivityItem> items = parseActivity(arr, [this](const QString &threadId) -> QString {
        if (const ChannelItem *ch = m_channels.find(threadId)) return ch->teamName + QStringLiteral(" › ") + ch->name;
        if (const ConversationItem *c = m_conversations.find(threadId)) return c->type == QLatin1String("oneToOne") ? QString() : c->title;
        return {};
    });
    // New unread entries since the last look (not on the first load): a notification each,
    // unless do-not-disturb.
    for (const ActivityItem &it : std::as_const(items)) {
        if (m_knownActivity.contains(it.id)) continue;
        m_knownActivity.insert(it.id);
        if (!m_activityLoaded || it.read || doNotDisturb()) continue;
        m_notifier.activity(it, notificationPicture(it.whoMri));
    }
    m_activityLoaded = true;
    m_allActivity = items;
    setActivityFilter(m_activityFilter); // applies the filter and emits activityChanged
    markCurrentRead(); // an entry about the chat in front is seen already
}

void Backend::setActivityFilter(const QString &filter)
{
    m_activityFilter = filter;
    QVector<ActivityItem> shown;
    for (const ActivityItem &it : std::as_const(m_allActivity))
        if (filter.isEmpty() || it.type.contains(filter, Qt::CaseInsensitive)) shown.push_back(it);
    m_activity.setItems(shown);
    emit activityChanged();
}

void Backend::markActivityRead()
{
    const auto &items = m_activity.items();
    if (items.isEmpty()) return;
    // The feed's consumption horizon (what Teams sets when the Activity view is shown), and each
    // unread entry's own "isread": the horizon alone left them unread at the next refresh.
    m_client.markRead(QString::fromLatin1(kActivityFeed), items.first().id, items.first().id);
    markActivityItemsRead([](const ActivityItem &) { return true; });
}

void Backend::markActivityItemRead(const QString &id)
{
    markActivityItemsRead([&id](const ActivityItem &it) { return it.id == id; });
}

void Backend::openActivityItem(const QString &id)
{
    const auto found = std::find_if(m_allActivity.cbegin(), m_allActivity.cend(), [&id](const ActivityItem &it) { return it.id == id; });
    if (found == m_allActivity.cend()) return;
    const ActivityItem item = *found; // a copy: the list may change under what follows
    markActivityItemRead(id);
    if (item.threadId.isEmpty()) return;
    selectConversation(item.threadId, item.who);
    if (item.messageId.isEmpty() || jumpToMessage(item.messageId)) return;
    qInfo().noquote() << "activity: message" << item.messageId << "is not in the database";
    // A channel reply opens its thread anyway: the thread reads its post and replies.
    if (currentIsChannel() && !item.replyChainId.isEmpty() && item.replyChainId != item.messageId) {
        openThread(item.replyChainId);
        emit jumpedTo(QString(), item.replyChainId, item.messageId);
        return;
    }
    emit jumpMissed();
}

void Backend::markActivityItemsRead(const std::function<bool(const ActivityItem &)> &which)
{
    bool changed = false;
    for (ActivityItem &it : m_allActivity) {
        if (it.read || !which(it)) continue;
        it.read = true;
        changed = true;
        m_client.markActivityItemRead(it.id);
        // In place, not a new list: the row clicked keeps running its handler (a new list
        // destroyed it mid-click, and the chat did not open).
        m_activity.markRead(it.id);
    }
    if (changed) emit activityChanged();
}

void Backend::pinChat(const QString &id, bool pinned)
{
    const ConversationItem *conv = m_conversations.find(id);
    if (!conv) return;
    m_client.setConversationProperty(id, QStringLiteral("favorite"), pinned ? QStringLiteral("true") : QStringLiteral("false"));
    m_conversations.setFlags(id, pinned, conv->muted);
}

void Backend::muteChat(const QString &id, bool muted)
{
    const ConversationItem *conv = m_conversations.find(id);
    if (!conv) return;
    m_client.setConversationProperty(id, QStringLiteral("alerts"), muted ? QStringLiteral("false") : QStringLiteral("true"));
    m_conversations.setFlags(id, conv->pinned, muted);
}

bool Backend::applyExclusions(ConversationItem &it)
{
    if (m_exclusions.isHidden(it.id, it.lastActivity)) return false;
    if (m_exclusions.isNotMember(it.id)) {
        it.notMember = true;
        it.unread = false; // it can never be read: it must not stay unread for ever
    }
    return true;
}

void Backend::markNotMember(const QString &id)
{
    const bool wasKnown = m_exclusions.isNotMember(id);
    if (!wasKnown) qInfo() << "not a member of chat" << id.left(14) + QStringLiteral("...") << "any more: it is read for good";
    m_exclusions.addNotMember(id);
    m_probing.remove(id);
    m_conversations.setNotMember(id);
    if (!wasKnown) m_cacheSaveTimer.start();
    if (id == m_currentConversationId) emit currentChatRemovedChanged();
}

void Backend::probeUnreadChats(const QVector<ConversationItem> &items)
{
    const QStringList ids = m_exclusions.chatsToProbe(items, m_probed, m_channelIds, m_currentConversationId, 20);
    if (ids.isEmpty()) return;
    const bool idle = m_probeQueue.isEmpty();
    for (const QString &id : ids) {
        m_probed.insert(id);
        m_probeQueue << id;
    }
    if (idle) probeNext();
}

void Backend::probeNext()
{
    if (m_probeQueue.isEmpty()) return;
    const QString id = m_probeQueue.takeFirst();
    // The chat may have been opened or settled meanwhile.
    if (id != m_currentConversationId && !m_exclusions.isNotMember(id)) {
        m_probing.insert(id);
        m_client.fetchReadHorizons(id);
    }
    if (!m_probeQueue.isEmpty()) QTimer::singleShot(std::chrono::milliseconds(300), this, &Backend::probeNext);
}

void Backend::hideLocally(const QString &id)
{
    const ConversationItem *c = m_conversations.find(id);
    m_exclusions.hide(id, c ? c->lastActivity : QDateTime::currentMSecsSinceEpoch());
    m_conversations.remove(id);
    if (m_currentConversationId == id) selectConversation(QString());
    m_cacheSaveTimer.start();
}

void Backend::hideChat(const QString &id)
{
    // A chat we are no longer in cannot be hidden on the service (it refuses): hide it here.
    if (m_exclusions.isNotMember(id)) { hideLocally(id); return; }
    m_client.setConversationProperty(id, QStringLiteral("hidden"), QStringLiteral("true"));
    m_conversations.remove(id);
    if (m_currentConversationId == id) selectConversation(QString());
}

void Backend::renameChat(const QString &id, const QString &title)
{
    if (title.trimmed().isEmpty()) return;
    m_client.setThreadTopic(id, title.trimmed());
    m_conversations.setTitle(id, title.trimmed());
}

void Backend::leaveChat(const QString &id)
{
    // Already out of it: there is nothing to leave, only the list entry to remove.
    if (m_exclusions.isNotMember(id)) { hideLocally(id); return; }
    m_client.removeMember(id, selfMri());
    m_conversations.remove(id);
    if (m_currentConversationId == id) selectConversation(QString());
}

void Backend::addMembers(const QString &id, const QStringList &mris)
{
    for (const QString &mri : mris) if (!mri.isEmpty()) m_client.addMember(id, mri);
    QTimer::singleShot(std::chrono::seconds(2), this, &Backend::loadPeople); // members and names again
}

void Backend::setQuote(const QString &messageId)
{
    if (m_quote.pick(m_messages, messageId)) emit quoteChanged();
}

void Backend::clearQuote()
{
    if (m_quote.isEmpty()) return;
    m_quote = {};
    emit quoteChanged();
}

void Backend::setThreadQuote(const QString &messageId)
{
    if (m_threadQuote.pick(m_thread, messageId)) emit threadQuoteChanged();
}

void Backend::clearThreadQuote()
{
    if (m_threadQuote.isEmpty()) return;
    m_threadQuote = {};
    emit threadQuoteChanged();
}

QString Backend::takeQuote(bool thread, QJsonObject *properties)
{
    PendingQuote &quote = thread ? m_threadQuote : m_quote;
    if (quote.isEmpty()) return {};
    const QString html = quote.take(properties);
    if (thread) emit threadQuoteChanged();
    else emit quoteChanged();
    return html;
}

void Backend::createMeeting(const QString &subject, const QDateTime &start, const QDateTime &end, const QStringList &attendees)
{
    if (subject.trimmed().isEmpty() || !start.isValid() || !end.isValid() || end <= start) { setError(tr("Meeting: invalid title or times.")); return; }
    m_oauth.accessToken(QStringLiteral("https://graph.microsoft.com"), [this, subject, start, end, attendees](const QString &token) {
        const QString tz = QString::fromLatin1(QTimeZone::systemTimeZoneId());
        QJsonArray people;
        for (const QString &a : attendees) {
            const QString address = a.trimmed();
            if (address.contains(QLatin1Char('@')))
                people.append(QJsonObject{{QStringLiteral("emailAddress"), QJsonObject{{QStringLiteral("address"), address}}}, {QStringLiteral("type"), QStringLiteral("required")}});
        }
        const QJsonObject body{
            {QStringLiteral("subject"), subject.trimmed()},
            {QStringLiteral("start"), QJsonObject{{QStringLiteral("dateTime"), start.toString(Qt::ISODate)}, {QStringLiteral("timeZone"), tz}}},
            {QStringLiteral("end"), QJsonObject{{QStringLiteral("dateTime"), end.toString(Qt::ISODate)}, {QStringLiteral("timeZone"), tz}}},
            {QStringLiteral("isOnlineMeeting"), true},
            {QStringLiteral("onlineMeetingProvider"), QStringLiteral("teamsForBusiness")},
            {QStringLiteral("attendees"), people}};
        QNetworkRequest req(QUrl(QStringLiteral("https://graph.microsoft.com/v1.0/me/events")));
        req.setRawHeader("Authorization", "Bearer " + token.toUtf8());
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        QNetworkReply *reply = m_downloads.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
        connect(reply, &QNetworkReply::finished, this, [this, reply] {
            reply->deleteLater();
            const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (reply->error() != QNetworkReply::NoError) {
                qWarning() << "createMeeting HTTP" << http << reply->readAll().left(300);
                setError(tr("Meeting not created (HTTP %1)").arg(http));
                return;
            }
            loadCalendarWeek(m_calendarWeekOffset);
        });
    });
}

void Backend::setUnreadOnly(bool on)
{
    if (m_unreadOnly == on) return;
    m_unreadOnly = on;
    m_filteredConversations.setUnreadOnly(on);
    emit unreadOnlyChanged();
}

void Backend::scheduleReminders(const QVector<CalendarEvent> &events)
{
    // One notification a few minutes before each upcoming event of this week, once.
    constexpr int kMinutesBefore = 5;
    const QDateTime now = QDateTime::currentDateTime();
    for (const CalendarEvent &ev : events) {
        if (m_reminded.contains(ev.id)) continue;
        const qint64 msecs = reminderDelayMsecs(ev, now, kMinutesBefore);
        if (msecs < 0) continue;
        m_reminded.insert(ev.id);
        const QString id = ev.id, subject = ev.subject;
        const bool canJoin = !ev.joinUrl.isEmpty(), hasChat = !ev.chatId.isEmpty();
        const QString when = QLocale().toString(ev.start.toLocalTime().time(), QLocale::ShortFormat);
        // Join and Open chat find the meeting by its id (actOn).
        QTimer::singleShot(std::chrono::milliseconds(msecs), this, [this, id, subject, when, canJoin, hasChat] {
            m_notifier.reminder(id, subject, when, kMinutesBefore, canJoin, hasChat);
        });
    }
}

void Backend::respondToEvent(const QString &iCalUid, const QString &response)
{
    // Microsoft Graph: find the event by iCalUId, then POST .../accept | decline | tentativelyAccept.
    static const QHash<QString, QString> actions{{QStringLiteral("accept"), QStringLiteral("Accepted")},
                                                 {QStringLiteral("decline"), QStringLiteral("Declined")},
                                                 {QStringLiteral("tentativelyAccept"), QStringLiteral("TentativelyAccepted")}};
    if (iCalUid.isEmpty() || !actions.contains(response)) return;
    m_oauth.accessToken(QStringLiteral("https://graph.microsoft.com"), [this, iCalUid, response](const QString &token) {
        QUrl url(QStringLiteral("https://graph.microsoft.com/v1.0/me/events"));
        QUrlQuery q;
        q.addQueryItem(QStringLiteral("$filter"), QStringLiteral("iCalUId eq '%1'").arg(QString(iCalUid).replace(QLatin1Char('\''), QStringLiteral("''"))));
        q.addQueryItem(QStringLiteral("$select"), QStringLiteral("id"));
        url.setQuery(q);
        QNetworkRequest req(url);
        req.setRawHeader("Authorization", "Bearer " + token.toUtf8());
        QNetworkReply *find = m_downloads.get(req);
        connect(find, &QNetworkReply::finished, this, [this, find, token, iCalUid, response] {
            find->deleteLater();
            const QJsonArray values = QJsonDocument::fromJson(find->readAll()).object().value(QLatin1String("value")).toArray();
            const QString id = values.isEmpty() ? QString() : values.first().toObject().value(QLatin1String("id")).toString();
            if (find->error() != QNetworkReply::NoError || id.isEmpty()) { setError(tr("Event not found in the calendar (Graph).")); return; }
            QNetworkRequest post(QUrl(QStringLiteral("https://graph.microsoft.com/v1.0/me/events/%1/%2").arg(id, response)));
            post.setRawHeader("Authorization", "Bearer " + token.toUtf8());
            post.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
            QNetworkReply *reply = m_downloads.post(post, QByteArray("{\"sendResponse\":true}"));
            connect(reply, &QNetworkReply::finished, this, [this, reply, iCalUid, response] {
                reply->deleteLater();
                if (reply->error() != QNetworkReply::NoError) {
                    setError(tr("Replying to the invitation failed (HTTP %1)").arg(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()));
                    return;
                }
                m_calendar.setMyResponse(iCalUid, actions.value(response));
            });
        });
    });
}

// ---- local cache -------------------------------------------------------------------------

QString Backend::cacheDir() const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/state");
    QDir().mkpath(dir);
    return dir;
}

QString Backend::storePath()
{
    return MessageStore::defaultPath();
}

void Backend::saveStateCache()
{
    if (m_state != State::Connected) return;
    QJsonArray conversations;
    for (int i = 0; i < m_conversations.rowCount(); ++i)
        if (const ConversationItem *c = m_conversations.find(m_conversations.index(i).data(ConversationModel::IdRole).toString()))
            conversations.append(conversationToJson(*c));
    QJsonObject people;
    for (auto it = m_people.cbegin(); it != m_people.cend(); ++it)
        people.insert(it.key(), QJsonObject{{QStringLiteral("name"), it->displayName}, {QStringLiteral("given"), it->givenName}, {QStringLiteral("email"), it->email},
                                            {QStringLiteral("jobTitle"), it->jobTitle}, {QStringLiteral("department"), it->department}});
    QJsonObject members;
    for (auto it = m_chatMembers.cbegin(); it != m_chatMembers.cend(); ++it) members.insert(it.key(), QJsonArray::fromStringList(it.value()));
    QJsonArray channels;
    for (const ChannelItem &c : m_channels.items()) channels.append(channelToJson(c));
    const QJsonObject state{{QStringLiteral("version"), 1}, {QStringLiteral("self"), m_selfSkypeName}, {QStringLiteral("selfName"), m_selfDisplayName},
                            {QStringLiteral("conversations"), conversations}, {QStringLiteral("people"), people},
                            {QStringLiteral("members"), members}, {QStringLiteral("channels"), channels}, {QStringLiteral("exclusions"), m_exclusions.toJson()},
                            {QStringLiteral("presence"), presenceToJson(m_presence)}};
    QFile f(cacheDir() + QStringLiteral("/state.json"));
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) f.write(QJsonDocument(state).toJson(QJsonDocument::Compact));
}

void Backend::loadStateCache()
{
    QFile f(cacheDir() + QStringLiteral("/state.json"));
    if (!f.open(QIODevice::ReadOnly)) return;
    const QJsonObject state = QJsonDocument::fromJson(f.readAll()).object();
    if (state.value(QLatin1String("version")).toInt() != 1) return;
    m_selfSkypeName = state.value(QLatin1String("self")).toString();
    m_selfDisplayName = state.value(QLatin1String("selfName")).toString();
    const QJsonObject people = state.value(QLatin1String("people")).toObject();
    for (auto it = people.begin(); it != people.end(); ++it) {
        const QJsonObject p = it.value().toObject();
        m_people.insert(it.key(), {p.value(QLatin1String("name")).toString(), p.value(QLatin1String("given")).toString(), p.value(QLatin1String("email")).toString(),
                                   p.value(QLatin1String("jobTitle")).toString(), p.value(QLatin1String("department")).toString()});
    }
    const QJsonObject members = state.value(QLatin1String("members")).toObject();
    for (auto it = members.begin(); it != members.end(); ++it) {
        QStringList list;
        for (const auto &m : it.value().toArray()) list << m.toString();
        m_chatMembers.insert(it.key(), list);
    }
    m_exclusions = ChatExclusions::fromJson(state.value(QLatin1String("exclusions")).toObject());
    // The last known availability: the rings show at once; the live presence replaces it.
    m_presence = presenceFromJson(state.value(QLatin1String("presence")).toObject());
    if (!m_presence.isEmpty()) { ++m_presenceRevision; emit presenceChanged(); }
    QVector<ConversationItem> conversations;
    for (const auto &v : state.value(QLatin1String("conversations")).toArray()) {
        ConversationItem it = conversationFromJson(v.toObject());
        if (applyExclusions(it)) conversations.push_back(it);
    }
    m_conversations.setItems(conversations);
    QVector<ChannelItem> channels;
    for (const auto &v : state.value(QLatin1String("channels")).toArray()) {
        const ChannelItem c = channelFromJson(v.toObject());
        channels.push_back(c);
        m_channelIds.insert(c.id);
    }
    m_channels.setItems(channels);
    if (!conversations.isEmpty()) {
        emit selfChanged();
        setStatus(tr("Saved data: %1 conversations (refreshing)").arg(conversations.size()));
    }
}

bool Backend::jumpToQuote(const QString &messageId, bool fromThread)
{
    if (quoteTarget(m_messages, m_thread, messageId, fromThread) == QuoteTarget::Thread) {
        emit jumpedTo(QString(), m_currentThreadId, messageId); // the thread pane scrolls to it
        return true;
    }
    if (jumpToMessage(messageId)) return true;
    emit quoteNotKept();
    return false;
}

void Backend::closeChatSearch()
{
    if (m_chatFilter.isEmpty()) return;
    m_chatFilter.clear();
    emit chatFilterChanged();
    runChatSearch();
}

bool Backend::jumpToMessage(const QString &messageId)
{
    // The view switching back from the search, and the stretch replacing its rows, put it at an end
    // for a moment; the pages that asks for would carry it away from the message (loadNewer, loadOlder).
    const QScopedValueRollback<bool> jumping(m_jumping, true);
    // Already shown: scrolled to and outlined, the messages loaded and the view's place kept.
    if (quoteTarget(m_messages, m_thread, messageId, false) == QuoteTarget::Chat) {
        closeChatSearch();
        emit jumpedTo(messageId, QString(), QString());
        return true;
    }
    const QString cid = m_currentConversationId;
    std::optional<MessageItem> hit = m_store->message(cid, messageId);
    if (!hit) return false;
    const bool channel = currentIsChannel();
    // A channel reply: the view goes to its post, and the thread opens beside it.
    QString threadId, replyId;
    if (channel && !hit->rootId.isEmpty() && hit->rootId != hit->id) {
        threadId = hit->rootId;
        replyId = hit->id;
        hit = m_store->message(cid, threadId);
        if (!hit) { openThread(threadId); emit jumpedTo(QString(), threadId, replyId); return true; }
    }
    QVector<MessageItem> older, newer;
    if (channel) {
        // Around the post's place in Teams' order: its activity (its newest reply).
        qint64 activity = hit->timestamp;
        for (const MessageItem &m : m_store->thread(cid, hit->id)) activity = std::max(activity, m.timestamp);
        ChannelMessages before = splitChannelMessages(m_store->newestPosts(cid, kJumpMessages / 2, activity + 1));
        ChannelMessages after = splitChannelMessages(m_store->newerPosts(cid, activity, kJumpMessages / 2));
        for (auto it = before.replies.cbegin(); it != before.replies.cend(); ++it) m_replies.insert(it.key(), it.value());
        for (auto it = after.replies.cbegin(); it != after.replies.cend(); ++it) m_replies.insert(it.key(), it.value());
        older = before.posts;
        newer = after.posts;
        m_awayFromNewest = newer.size() >= kJumpMessages / 2;
    } else {
        older = m_store->newest(cid, kJumpMessages, hit->timestamp + 1); // the message and those before it
        newer = m_store->newer(cid, hit->timestamp, kJumpMessages);
        m_awayFromNewest = newer.size() >= kJumpMessages;
    }
    closeChatSearch(); // the view is the chat again, at that point of its history
    m_messages.setItems(newer + older);
    m_messagesFromCache = false;
    m_loadingOlder = false;
    m_autoFillPages = kMaxAutoFillPages; // no automatic older pages under the stretch shown
    m_oldestLoadedMs = older.isEmpty() ? hit->timestamp : older.constLast().timestamp;
    m_hasMoreHistory = !m_store->newest(cid, 1, m_oldestLoadedMs).isEmpty() || (m_listLoaded && !fullHistoryComplete());
    emit historyChanged();
    if (!threadId.isEmpty()) openThread(threadId);
    emit jumpedTo(hit->id, threadId, replyId);
    return true;
}

void Backend::loadNewer()
{
    if (!m_awayFromNewest || m_messages.items().isEmpty() || m_jumping) return;
    const QString cid = m_currentConversationId;
    const MessageItem &newestShown = m_messages.items().constFirst();
    const qint64 after = currentIsChannel() && newestShown.activity > 0 ? newestShown.activity : newestShown.timestamp;
    QVector<MessageItem> newer;
    int limit = kJumpMessages;
    if (currentIsChannel()) {
        limit = kJumpMessages / 2;
        ChannelMessages split = splitChannelMessages(m_store->newerPosts(cid, after, limit));
        for (auto it = split.replies.cbegin(); it != split.replies.cend(); ++it) m_replies.insert(it.key(), it.value());
        newer = split.posts;
    } else {
        newer = m_store->newer(cid, after, limit);
    }
    if (!newer.isEmpty()) m_messages.merge(newer);
    if (newer.size() < limit) showNewest(); // met the newest kept: back to following the chat live
    else emit historyChanged();
}

void Backend::jumpToNewest()
{
    if (!m_awayFromNewest) return;
    m_messages.setItems({});
    showNewest();
}

void Backend::showNewest()
{
    // The newest messages from the database, then from the service (merged into what is shown).
    m_awayFromNewest = false;
    m_autoFillPages = 0;
    if (m_messages.items().isEmpty()) {
        m_oldestLoadedMs = 0;
        m_hasMoreHistory = false;
        loadMessagesCache(m_currentConversationId);
    }
    if (m_listLoaded && !currentChatRemoved()) m_client.fetchMessages(m_currentConversationId);
    emit historyChanged();
}

bool Backend::loadMessagesCache(const QString &conversationId)
{
    QVector<MessageItem> posts;
    if (m_channelIds.contains(conversationId)) {
        // A channel's posts and their replies are kept together: the posts to show, the replies to
        // their threads (as handleMessages puts them).
        ChannelMessages split = splitChannelMessages(m_store->newestPosts(conversationId, kOpenPosts));
        m_replies = std::move(split.replies);
        posts = split.posts;
    } else {
        posts = m_store->newest(conversationId, kOpenMessages);
    }
    if (posts.isEmpty()) return false;
    m_messages.setItems(posts);
    m_messagesFromCache = true;
    // More above in the database: scrolling up reads it while offline.
    m_hasMoreHistory = !m_store->newest(conversationId, 1, posts.constLast().timestamp).isEmpty();
    return true;
}

bool Backend::storeCoversOlder() const
{
    const QVector<MessageItem> &shown = m_messages.items();
    if (shown.isEmpty()) return false;
    const qint64 before = shown.constLast().timestamp;
    const HistoryState s = m_store->history(m_currentConversationId);
    return s.newest > 0 && before <= s.newest && (s.beginning || before > s.oldest);
}

void Backend::loadOlderFromStore(bool online)
{
    const QVector<MessageItem> &shown = m_messages.items();
    if (shown.isEmpty()) { m_hasMoreHistory = false; emit historyChanged(); return; }
    // A channel pages by its posts' activity (the order they are in), a chat by time.
    const qint64 before = currentIsChannel() && shown.constLast().activity > 0 ? shown.constLast().activity : shown.constLast().timestamp;
    QVector<MessageItem> older;
    int limit = kOlderMessages;
    if (currentIsChannel()) {
        ChannelMessages split = splitChannelMessages(m_store->newestPosts(m_currentConversationId, kOlderPosts, before));
        for (auto it = split.replies.cbegin(); it != split.replies.cend(); ++it) m_replies.insert(it.key(), it.value());
        older = split.posts;
        limit = kOlderPosts;
    } else {
        older = m_store->newest(m_currentConversationId, kOlderMessages, before);
    }
    m_hasMoreHistory = older.size() >= limit;
    if (online) {
        // Past what is kept whole, the next page comes from the service, from here back.
        if (!older.isEmpty() && (m_oldestLoadedMs == 0 || older.constLast().timestamp < m_oldestLoadedMs))
            m_oldestLoadedMs = older.constLast().timestamp;
        if (!m_store->history(m_currentConversationId).beginning) m_hasMoreHistory = true;
    }
    if (!older.isEmpty()) m_messages.appendOlder(older);
    emit historyChanged();
}

bool Backend::fullHistoryComplete() const
{
    if (m_currentConversationId.isEmpty()) return false;
    const HistoryState s = m_store->history(m_currentConversationId);
    return s.newest > 0 && s.beginning && s.gapBefore == 0;
}

bool Backend::keepFullHistory() const
{
    return !m_currentConversationId.isEmpty() && m_store->keepsFullHistory(m_currentConversationId);
}

QString Backend::fullHistoryStatus() const
{
    if (m_currentConversationId.isEmpty()) return {};
    return HistoryCrawler::statusText(m_store->history(m_currentConversationId), m_store->keepsFullHistory(m_currentConversationId));
}

void Backend::setKeepFullHistory(bool keep)
{
    if (m_currentConversationId.isEmpty()) return;
    m_crawler->setKeep(m_currentConversationId, keep);
}

void Backend::searchMessages(const QString &text)
{
    m_searchQuery = text.trimmed();
    if (m_searchQuery.isEmpty()) { m_messageResults.clear(); emit messageResultsChanged(); return; }
    runSearch();
    // First search of the session: the newest page of every chat not seen yet, one at a time.
    if (!m_indexedAll && m_indexQueue.isEmpty() && m_state == State::Connected) {
        m_indexedAll = true;
        for (int i = 0; i < m_conversations.rowCount(); ++i) {
            const QString id = m_conversations.data(m_conversations.index(i), ConversationModel::IdRole).toString();
            if (!m_store->has(id) && !m_channelIds.contains(id) && id != m_currentConversationId
                && !id.startsWith(QLatin1String("19:meeting_"))) m_indexQueue << id;
        }
        indexNext();
    }
}

void Backend::indexNext()
{
    m_indexTimeout.stop();
    emit messageResultsChanged(); // "indexing" and the count
    if (m_indexQueue.isEmpty()) { if (!m_searchQuery.isEmpty()) runSearch(); return; }
    m_client.fetchMessages(m_indexQueue.first());
    // A page that never comes (error, throttling) must not stop the rest.
    m_indexTimeout.start();
}

void Backend::runSearch()
{
    // Everything kept in the database, newest first: chats and channels, history crawled or scrolled to.
    m_messageResults.clear();
    for (const QVariant &hit : m_store->search(m_searchQuery, 100)) {
        QVariantMap m = hit.toMap();
        const QString id = m.value(QStringLiteral("conversationId")).toString();
        const ConversationItem *conv = m_conversations.find(id);
        const ChannelItem *channel = m_channels.find(id);
        const QString title = conv ? conv->title : (channel ? channel->teamName + QStringLiteral(" › ") + channel->name : QString());
        m.insert(QStringLiteral("title"), Demo::title(title));
        m.insert(QStringLiteral("who"), Demo::name(m.value(QStringLiteral("who")).toString()));
        m.insert(QStringLiteral("text"), Demo::text(m.value(QStringLiteral("text")).toString()));
        m_messageResults << m;
    }
    emit messageResultsChanged();
}

QVariantMap Backend::personInfo(const QString &mri) const
{
    const Person p = m_people.value(mri);
    if (Demo::enabled())
        return {{QStringLiteral("mri"), mri}, {QStringLiteral("name"), Demo::name(p.displayName)}, {QStringLiteral("email"), QStringLiteral("name@example.com")},
                {QStringLiteral("jobTitle"), QStringLiteral("Product manager")}, {QStringLiteral("department"), QStringLiteral("Engineering")},
                {QStringLiteral("presence"), m_presence.value(mri)}};
    return {{QStringLiteral("mri"), mri}, {QStringLiteral("name"), p.displayName}, {QStringLiteral("email"), p.email},
            {QStringLiteral("jobTitle"), p.jobTitle}, {QStringLiteral("department"), p.department},
            {QStringLiteral("presence"), m_presence.value(mri)}};
}
