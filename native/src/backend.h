#pragma once

#include <QCoreApplication>
#include <QDateTime>
#include <QNetworkAccessManager>
#include "showcase.h"
#include <QObject>
#include <memory>
#include <QPointer>
#include <QProcess>
#include <QSet>
#include <QSortFilterProxyModel>
#include <QString>
#include <QTimer>
#include "avatarcache.h"
#include "chatparser.h"
#include "fileuploader.h"
#include "mediacache.h"
#include "nativecall.h"
#include "notifier.h"
#include "windowstate.h"
#include "demo.h"
#include "screencast.h"
#include "historycrawler.h"
#include "messagestore.h"
#include "models.h"
#include "chatexclusions.h"
#include "oauth.h"
#include "teamsclient.h"
#include "trouter.h"

class Backend : public QObject
{
    Q_OBJECT
public:
    enum class State { Starting, SignedOut, WaitingForCode, Connecting, Connected };
    Q_ENUM(State)

private:
    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorMessageChanged)
    Q_PROPERTY(QString userCode READ userCode NOTIFY deviceCodeChanged)
    Q_PROPERTY(QString verificationUrl READ verificationUrl NOTIFY deviceCodeChanged)
    Q_PROPERTY(ConversationModel* conversations READ conversations CONSTANT)
    // Same rows, filtered by setConversationFilter() (search box).
    Q_PROPERTY(ConversationFilter* filteredConversations READ filteredConversations CONSTANT)
    Q_PROPERTY(ChannelModel* channels READ channels CONSTANT)
    Q_PROPERTY(ActivityModel* activity READ activity CONSTANT)
    Q_PROPERTY(int activityUnread READ activityUnread NOTIFY activityChanged)
    Q_PROPERTY(MessageModel* messages READ messages CONSTANT)
    Q_PROPERTY(QString currentConversationId READ currentConversationId NOTIFY currentConversationChanged)
    Q_PROPERTY(QString currentConversationTitle READ currentConversationTitle NOTIFY currentConversationChanged)
    Q_PROPERTY(QString selfDisplayName READ selfDisplayName NOTIFY selfChanged)
    Q_PROPERTY(bool currentIsChannel READ currentIsChannel NOTIFY currentConversationChanged)
    // The service says we are no longer a member of the open chat: its messages cannot be read.
    Q_PROPERTY(bool currentChatRemoved READ currentChatRemoved NOTIFY currentChatRemovedChanged)
    // Search inside the open chat: the messages loaded so far, filtered by text.
    // Ctrl+F: the open conversation's messages in the database that hold every word of
    // chatFilter, newest first (at most kChatHits), and how many match in all.
    Q_PROPERTY(QString chatFilter READ chatFilter WRITE setChatFilter NOTIFY chatFilterChanged)
    Q_PROPERTY(MessageModel* chatHits READ chatHits CONSTANT)
    Q_PROPERTY(int chatHitCount READ chatHitCount NOTIFY chatHitsChanged)
    Q_PROPERTY(bool hasMoreHistory READ hasMoreHistory NOTIFY historyChanged)
    Q_PROPERTY(bool loadingOlder READ loadingOlder NOTIFY historyChanged)
    // Channels: the open thread (post + replies), newest first like `messages`.
    Q_PROPERTY(MessageModel* thread READ thread CONSTANT)
    Q_PROPERTY(CalendarModel* calendar READ calendar CONSTANT)
    // Bumped when profile pictures arrive, so bindings on avatarUrl() re-evaluate.
    Q_PROPERTY(int avatarRevision READ avatarRevision NOTIFY avatarsChanged)
    Q_PROPERTY(int mediaRevision READ mediaRevision NOTIFY mediaChanged)
    Q_PROPERTY(int presenceRevision READ presenceRevision NOTIFY presenceChanged)
    // "Mario sta scrivendo..." for the open conversation, or "".
    Q_PROPERTY(QString typingText READ typingText NOTIFY typingChanged)
    // True while the push channel (Trouter) is up: updates arrive instantly.
    Q_PROPERTY(bool realtime READ realtime NOTIFY realtimeChanged)
    Q_PROPERTY(bool uploading READ uploading NOTIFY uploadingChanged)
    Q_PROPERTY(bool downloading READ downloading NOTIFY downloadingChanged)
    // Native calls (prototype): state text and whether a call is on.
    Q_PROPERTY(QString nativeCallState READ nativeCallState NOTIFY nativeCallChanged)
    Q_PROPERTY(bool nativeCallActive READ nativeCallActive NOTIFY nativeCallChanged)
    Q_PROPERTY(bool nativeCallIncoming READ nativeCallIncoming NOTIFY nativeCallChanged)
    // Video in the native call: our camera, and whether the other side is sending video.
    Q_PROPERTY(bool cameraOn READ cameraOn NOTIFY nativeCallChanged)
    Q_PROPERTY(bool remoteVideo READ remoteVideo NOTIFY nativeCallChanged)
    Q_PROPERTY(bool sharingOn READ sharingOn NOTIFY nativeCallChanged)
    Q_PROPERTY(bool remoteShare READ remoteShare NOTIFY nativeCallChanged)
    Q_PROPERTY(QString selfMriValue READ selfMri NOTIFY selfChanged)
    // Chats with unread messages (tray, task manager badge).
    Q_PROPERTY(int unreadCount READ unreadCount NOTIFY unreadCountChanged)
    // 0..1 while a file uploads, -1 otherwise.
    Q_PROPERTY(double uploadProgress READ uploadProgress NOTIFY uploadingChanged)
    // New chat: people found for the last searchPeople() query: [{mri, name, email}]
    Q_PROPERTY(QVariantList peopleResults READ peopleResults NOTIFY peopleResultsChanged)
    Q_PROPERTY(QString calendarTitle READ calendarTitle NOTIFY calendarChanged)
    Q_PROPERTY(int calendarWeekOffset READ calendarWeekOffset NOTIFY calendarChanged)
    // The chat of the call in progress (the open one for a call started from it, the meeting's
    // chat, the one-to-one chat with the caller): "" when there is none or no call.
    Q_PROPERTY(QString callChatId READ callChatId NOTIFY nativeCallChanged)
    Q_PROPERTY(QString callChatTitle READ callChatTitle NOTIFY nativeCallChanged)
    Q_PROPERTY(QString currentThreadId READ currentThreadId NOTIFY currentThreadChanged)
    // Start-up from the cache (connection.h): the window shows the cached chat list while it
    // connects, with this line at the bottom ("" hides it); the login page only without a session;
    // and a session that ended while the app ran keeps the list with a "Sign in again" banner.
    Q_PROPERTY(QString connectionStatus READ connectionStatus NOTIFY connectionChanged)
    Q_PROPERTY(bool loginPageShown READ loginPageShown NOTIFY connectionChanged)
    Q_PROPERTY(bool sessionEnded READ sessionEnded NOTIFY connectionChanged)
    // Channels shown among the chats as well (chosen in the Teams tab, kept on this computer): each
    // is a pinned row of the chat list, "Team › Channel".
    Q_PROPERTY(QStringList channelsInChats READ channelsInChats NOTIFY channelsInChatsChanged)

public:
    explicit Backend(QObject *parent = nullptr);

    State state() const { return m_state; }
    QString statusMessage() const { return m_status; }
    QString errorMessage() const { return m_error; }
    QString userCode() const { return m_userCode; }
    QString connectionStatus() const { return m_connectionStatus; }
    bool loginPageShown() const { return m_loginPageShown; }
    bool sessionEnded() const { return m_sessionEnded; }
    QStringList channelsInChats() const { return m_channelsInChats; }
    Q_INVOKABLE void setChannelInChats(const QString &id, bool shown);
    // A chat or channel the app knows (from the cache or the service), to reopen at start-up.
    Q_INVOKABLE bool hasConversation(const QString &id) const { return m_conversations.find(id) || m_channels.find(id); }
    QString verificationUrl() const { return m_verificationUrl; }
    ConversationModel* conversations() { return &m_conversations; }
    ConversationFilter* filteredConversations() { return &m_filteredConversations; }
    ChannelModel* channels() { return &m_channels; }
    ActivityModel* activity() { return &m_activity; }
    int activityUnread() const { return m_activity.unreadCount(); }
    MessageModel* messages() { return &m_messages; }
    QString currentConversationId() const { return m_currentConversationId; }
    QString currentConversationTitle() const { return Demo::title(m_currentConversationTitle); }
    QString selfDisplayName() const { return Demo::name(m_selfDisplayName); }
    bool currentIsChannel() const { return m_channelIds.contains(m_currentConversationId); }
    bool currentChatRemoved() const { return m_exclusions.isNotMember(m_currentConversationId); }
    bool hasMoreHistory() const { return m_hasMoreHistory; }
    MessageModel *chatHits() { return &m_chatHits; }
    int chatHitCount() const { return m_chatHitCount; }
    QString chatFilter() const { return m_chatFilter; }
    void setChatFilter(const QString &text);
    bool loadingOlder() const { return m_loadingOlder; }
    MessageModel* thread() { return &m_thread; }
    CalendarModel* calendar() { return &m_calendar; }
    int avatarRevision() const { return m_avatarRevision; }
    int mediaRevision() const { return m_mediaRevision; }
    int presenceRevision() const { return m_presenceRevision; }
    QString typingText() const { return Demo::enabled() && !m_typingText.isEmpty() ? tr("%1 is typing...").arg(Demo::name(m_typingText)) : m_typingText; }
    bool realtime() const { return m_trouter.isConnected(); }
    bool uploading() const { return m_uploading || m_files.busy(); }
    bool downloading() const { return m_downloading; }
    QString nativeCallState() const { return m_nativeCall.state(); }
    bool nativeCallActive() const { return m_nativeCall.isActive(); }
    bool nativeCallIncoming() const { return m_nativeCall.isIncoming(); }
    Q_INVOKABLE void acceptNativeCall() { m_nativeCall.accept(); }
    Q_INVOKABLE void rejectNativeCall() { m_declinedHere = true; m_nativeCall.reject(); }
    // A request a later start handed to this window (StartRequest), already checked: a chat or an
    // Activity entry opened, the ringing call answered or declined, a download opened or shown, a
    // meeting joined or its chat opened. False when the window should stay where it is (a call
    // declined, a download opened by another app).
    bool actOn(const QStringList &request);
    Q_INVOKABLE void startNativeTestCall();
    // Native audio call to the other person of the open one-to-one chat.
    Q_INVOKABLE void startNativeCall();
    Q_PROPERTY(bool canNativeCall READ canNativeCall NOTIFY currentConversationChanged)
    bool canNativeCall() const;
    Q_INVOKABLE void hangUpNativeCall() { m_nativeCall.hangUp(); }
    // The call bar's line of a call that is over (a failure stays until dismissed).
    Q_INVOKABLE void dismissNativeCallState() { m_nativeCall.dismissState(); }
    Q_INVOKABLE void muteNativeCall(bool muted) { m_nativeCall.setMuted(muted); }
    bool cameraOn() const { return m_nativeCall.cameraEnabled(); }
    bool remoteVideo() const { return m_nativeCall.remoteVideoActive(); }
    bool sharingOn() const { return m_nativeCall.screenShareEnabled() || m_screenCast.active(); }
    bool remoteShare() const { return m_nativeCall.remoteShareActive(); }
    Q_INVOKABLE void setCameraEnabled(bool on);
    // Screen sharing: the system asks which screen or window; stops with the call too.
    Q_INVOKABLE void startScreenShare();
    Q_INVOKABLE void stopScreenShare();
    // The QML VideoOutput sinks (VideoOutput.videoSink): remote video, camera preview, remote screen.
    Q_INVOKABLE void setVideoSinks(QObject *remote, QObject *local, QObject *share);
    int unreadCount() const { return m_unreadCount; }
    double uploadProgress() const { return m_files.busy() ? m_uploadProgress : -1; }
    QVariantList peopleResults() const { return m_peopleResults; }
    // "Available", "Busy", "DoNotDisturb", "Away", "BeRightBack", "Offline"... or "" if unknown.
    Q_INVOKABLE QString presenceOf(const QString &mri) const { return m_presence.value(mri); }
    // Local URL of an image shown in a message, or "" (then downloaded in the background).
    Q_INVOKABLE QString mediaUrl(const QString &remoteUrl) { return m_media.urlFor(remoteUrl); }
    // A downloaded picture that is a GIF: drawn animated (MediaCache::isAnimated).
    Q_INVOKABLE bool mediaAnimated(const QString &remoteUrl) const { return m_media.isAnimated(remoteUrl); }
    // A downloaded picture's size (MediaCache::sizeOf): its bubble's place before it is decoded.
    Q_INVOKABLE QSize mediaSize(const QString &remoteUrl) { return m_media.sizeOf(remoteUrl); }
    // The local picture of a reaction that is an organization's own emoji, once downloaded ("" for
    // other reactions, before the connection, or while it downloads; mediaRevision tells when).
    Q_INVOKABLE QString reactionPicture(const QString &key, bool animated = false);
    // Local URL of a user's profile picture, or "" (then fetched in the background).
    Q_INVOKABLE QString avatarUrl(const QString &mri) { return m_avatars.urlFor(mri); }
    QString calendarTitle() const { return m_calendarTitle; }
    int calendarWeekOffset() const { return m_calendarWeekOffset; }
    QString currentThreadId() const { return m_currentThreadId; }
    QString callChatId() const;
    QString callChatTitle() const { return m_nativeCall.isActive() ? m_nativeCall.peerName() : QString(); }

    Q_INVOKABLE void startLogin();
    Q_INVOKABLE void cancelLogin();
    Q_INVOKABLE void copyToClipboard(const QString &text);
    Q_INVOKABLE void setConversationFilter(const QString &text);
    // Chat list filter: only chats with unread messages.
    Q_PROPERTY(bool unreadOnly READ unreadOnly WRITE setUnreadOnly NOTIFY unreadOnlyChanged)
    bool unreadOnly() const { return m_unreadOnly; }
    void setUnreadOnly(bool on);
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void logout();
    // fallbackTitle: shown when the conversation is not in the list (e.g. an older meeting chat).
    Q_INVOKABLE void selectConversation(const QString &id, const QString &fallbackTitle = QString());
    Q_INVOKABLE void sendMessage(const QString &text);
    // Members of the open chat (for @mentions): [{mri, name}]; a channel's are its team's roster,
    // fetched when one of its channels is first opened (by name). Changes with the conversation,
    // and when the roster or new names come in.
    Q_PROPERTY(QVariantList currentMembers READ currentMembers NOTIFY currentMembersChanged)
    QVariantList currentMembers() const;
    // mentions: [{mri, name}] of the "@Name" occurrences in text; inThread: channel reply.
    Q_INVOKABLE void sendMessageWithMentions(const QString &text, const QVariantList &mentions, bool inThread);
    // The text (with its mentions, may be empty) and pictures (file URLs) as one message, the pictures
    // after the text (PictureMessage). Returns the send's number for picturesMessageDone, or 0 when it
    // could not start (the error line says why): the message box then keeps what was in it.
    Q_INVOKABLE int sendWithPictures(const QString &text, const QVariantList &mentions, const QVariantList &pictures, bool inThread);
    // Loads the previous history page of the open conversation (scrolling up).
    Q_INVOKABLE void loadOlder();
    // Jump to a message (a Ctrl+F hit): a message the chat shows already is only scrolled to; otherwise
    // the view shows the stretch of history around it, from the database, and jumpedTo says where to scroll; a channel reply opens its thread beside its post.
    // While that stretch is shown (awayFromNewest), new messages are kept but not added to it;
    // scrolling down loads the next messages (loadNewer) until it meets the newest, and
    // jumpToNewest goes straight back. False, and nothing changes, when the database does not
    // have the message.
    Q_PROPERTY(bool awayFromNewest READ awayFromNewest NOTIFY historyChanged)
    bool awayFromNewest() const { return m_awayFromNewest; }
    Q_INVOKABLE bool jumpToMessage(const QString &messageId);
    // A click on a reply's quote (fromThread: in the thread pane): the quoted message of the open
    // thread scrolls the thread, any other goes through jumpToMessage. When the database does not
    // have it, quoteNotKept, and false.
    Q_INVOKABLE bool jumpToQuote(const QString &messageId, bool fromThread);
    // Every chat and channel for "Go to chat" (Ctrl+G), newest first (goToTargets in models.h).
    Q_INVOKABLE QVariantList goToTargets() const { return ::goToTargets(m_conversations, m_channels); }
    Q_INVOKABLE void loadNewer();
    Q_INVOKABLE void jumpToNewest();
    // "Keep full history" of the open conversation (historycrawler.h), and how far it has got:
    // "Keeping full history: back to 3 March 2024", "Full history kept"; empty when not kept.
    Q_PROPERTY(bool keepFullHistory READ keepFullHistory NOTIFY fullHistoryChanged)
    Q_PROPERTY(QString fullHistoryStatus READ fullHistoryStatus NOTIFY fullHistoryChanged)
    // Every message of the open conversation is in the database ("Full history kept").
    Q_PROPERTY(bool fullHistoryComplete READ fullHistoryComplete NOTIFY fullHistoryChanged)
    bool fullHistoryComplete() const;
    bool keepFullHistory() const;
    QString fullHistoryStatus() const;
    Q_INVOKABLE void setKeepFullHistory(bool keep);
    Q_INVOKABLE void openThread(const QString &postId);
    Q_INVOKABLE void closeThread();
    Q_INVOKABLE void sendReply(const QString &text);
    // Calendar, one week at a time: 0 = this week, -1 = last week, 1 = next week.
    Q_INVOKABLE void loadCalendarWeek(int weekOffset);
    // response: "accept", "decline" or "tentativelyAccept" (Microsoft Graph).
    Q_INVOKABLE void respondToEvent(const QString &iCalUid, const QString &response);
    // Adds the user's reaction `key` to a message of the open conversation, or removes it.
    Q_INVOKABLE void toggleReaction(const QString &messageId, const QString &key);
    // The six classic Teams reactions, for the picker: [{key, emoji}].
    Q_INVOKABLE void editMessage(const QString &messageId, const QString &text);
    Q_INVOKABLE void deleteMessage(const QString &messageId);
    // Called while the user types; sends "is typing" at most every few seconds.
    Q_INVOKABLE void userTyping();
    Q_INVOKABLE void searchPeople(const QString &text);
    // Opens the one-to-one chat with this person, creating it if needed.
    Q_INVOKABLE void startChatWith(const QString &mri, const QString &name);
    // A picture in the clipboard (Ctrl+V in the message box stages it with stageClipboardImage).
    Q_INVOKABLE bool clipboardHasImage() const;
    // Any file: uploaded to OneDrive / the channel's SharePoint folder and shared as Teams does.
    Q_INVOKABLE void sendFile(const QUrl &file, bool inThread);
    // Files staged in the composer that are not pictures (those go with sendWithPictures), sent
    // through OneDrive/SharePoint one after the other. `urls`: file URLs.
    // The devices of a kind ("audioInput", "audioOutput", "camera") for the settings page: a list of
    // {id, name} whose first entry is the system default (id ""), the choice kept in the settings
    // ("" for the default) and a new choice. A call uses them when it starts (the camera, when turned on).
    Q_INVOKABLE QVariantList mediaDevices(const QString &kind) const;
    Q_INVOKABLE QString selectedDevice(const QString &kind) const;
    Q_INVOKABLE void selectDevice(const QString &kind, const QString &id);
    Q_INVOKABLE void sendAttachments(const QVariantList &urls, bool inThread);
    // The picture in the clipboard saved as a file (a day in the cache folder); empty URL on failure.
    Q_INVOKABLE QUrl stageClipboardImage();
    // Native video call: an audio call whose camera goes on once connected.
    Q_INVOKABLE void startNativeVideoCall();
    // "Ask agent": runs the operator's agent command (Preferences::agentCommand) on the open
    // conversation (agentlauncher.h). Returns a message for the window when it could not, else empty.
    Q_INVOKABLE QString askAgent(const QString &command);
    // Attachments: a shared file (from a message's files) or a picture, into ~/Downloads.
    Q_INVOKABLE void downloadFile(const QVariantMap &file);
    Q_INVOKABLE void saveImage(const QString &remoteUrl);
    Q_INVOKABLE void joinMeeting(const QString &joinUrl);
    // Chat management (Teams: favorite = pinned, alerts off = muted, hidden; group title and members).
    Q_INVOKABLE void pinChat(const QString &id, bool pinned);
    Q_INVOKABLE void muteChat(const QString &id, bool muted);
    Q_INVOKABLE void hideChat(const QString &id);
    Q_INVOKABLE void renameChat(const QString &id, const QString &title);
    Q_INVOKABLE void leaveChat(const QString &id);
    Q_INVOKABLE void addMembers(const QString &id, const QStringList &mris);
    // Activity feed: everything read; filter "" (all), "mention", "reaction", "reply".
    Q_INVOKABLE void markActivityRead();
    // One Activity entry read (clicked in the Activity tab, or its notification).
    Q_INVOKABLE void markActivityItemRead(const QString &id);
    // An Activity entry opened (clicked in the Activity tab, or its notification): its chat at the
    // message it is about (jumpToMessage), and the entry read. A message the database does not have
    // opens the chat at the newest and emits jumpMissed; a channel reply still opens its thread.
    Q_INVOKABLE void openActivityItem(const QString &id);
    // Search in the messages this client has seen: the open chats' pages, the local cache
    // and, on the first search, the newest page of every chat (fetched one by one).
    Q_INVOKABLE void searchMessages(const QString &text);
    Q_PROPERTY(QVariantList messageResults READ messageResults NOTIFY messageResultsChanged)
    Q_PROPERTY(bool indexing READ indexing NOTIFY messageResultsChanged)
    QVariantList messageResults() const { return m_messageResults; }
    bool indexing() const { return !m_indexQueue.isEmpty(); }
    // Quoting a message in the next one sent (Teams "reply" blockquote): the chat's, from its list,
    // and the open thread's, from the thread's (PendingQuote).
    Q_INVOKABLE void setQuote(const QString &messageId);
    Q_INVOKABLE void clearQuote();
    Q_INVOKABLE void setThreadQuote(const QString &messageId);
    Q_INVOKABLE void clearThreadQuote();
    // A Teams meeting in the calendar (Microsoft Graph); attendees: e-mail addresses.
    Q_INVOKABLE void createMeeting(const QString &subject, const QDateTime &start, const QDateTime &end, const QStringList &attendees);
    Q_PROPERTY(QString activityFilter READ activityFilter WRITE setActivityFilter NOTIFY activityChanged)
    // Demo mode helpers (screenshots): the tab to open at start (OMATEAMS_START_TAB: its name, as
    // "activity", or its place in the bar), or "".
    Q_PROPERTY(QString startTab READ startTab CONSTANT)
    QString startTab() const { return qEnvironmentVariable("OMATEAMS_START_TAB").trimmed(); }
    Q_PROPERTY(QString quoteWho READ quoteWho NOTIFY quoteChanged)
    Q_PROPERTY(QString quoteText READ quoteText NOTIFY quoteChanged)
    Q_PROPERTY(QString threadQuoteWho READ threadQuoteWho NOTIFY threadQuoteChanged)
    Q_PROPERTY(QString threadQuoteText READ threadQuoteText NOTIFY threadQuoteChanged)
    QString activityFilter() const { return m_activityFilter; }
    void setActivityFilter(const QString &filter);
    QString quoteWho() const { return Demo::name(m_quote.who); }
    QString quoteText() const { return Demo::text(m_quote.text); }
    QString threadQuoteWho() const { return Demo::name(m_threadQuote.who); }
    QString threadQuoteText() const { return Demo::text(m_threadQuote.text); }
    // Own status: "Available", "Busy", "DoNotDisturb", "BeRightBack", "Away", "Offline".
    Q_INVOKABLE void setMyAvailability(const QString &availability);
    Q_INVOKABLE void setStatusMessage(const QString &message);

signals:
    void stateChanged();
    void connectionChanged();
    void channelsInChatsChanged();
    void statusMessageChanged();
    void errorMessageChanged();
    void deviceCodeChanged();
    void currentConversationChanged();
    void currentMembersChanged();
    void currentChatRemovedChanged();
    void historyChanged();
    void fullHistoryChanged();
    void currentThreadChanged();
    void calendarChanged();
    void avatarsChanged();
    void mediaChanged();
    void presenceChanged();
    void typingChanged();
    void realtimeChanged();
    void uploadingChanged();
    void downloadingChanged();
    void nativeCallChanged();
    void unreadCountChanged();
    void unreadOnlyChanged();
    void activityChanged();
    void quoteChanged();
    void threadQuoteChanged();
    // A sendWithPictures send ended: sent, or nothing went out (the message box keeps it).
    void picturesMessageDone(int id, bool sent);
    void messageResultsChanged();
    void chatFilterChanged();
    void chatHitsChanged();
    // After jumpToMessage: the message to scroll to and mark, the thread opened for it ("" for
    // none), and the reply in that thread that was asked for (scrolled to and marked there).
    void jumpedTo(const QString &messageId, const QString &threadId, const QString &replyId);
    // After openActivityItem: the message is not in the database, the chat shows its newest.
    void jumpMissed();
    // jumpToQuote found no such message saved: the chat page says so under its title.
    void quoteNotKept();
    void peopleResultsChanged();
    void selfChanged();
    // A notification was clicked: the UI should show this conversation.
    void openConversationRequested(const QString &id);
    // The organization's emoji list (EmojiCatalog::parseCustomEmoji reads it).
    void customEmojiFetched(const QJsonObject &reply);

private:
    void setState(State s);
    void setStatus(const QString &s);
    void setError(const QString &e);
    void connectChat();
    void onSkypeToken(const QString &token, const QString &region, int expiresInSecs);
    void onClientError(const QString &context, int httpStatus, const QString &message);
    void onAuthFailed(const QString &message, bool sessionLost);
    void resetChatState();
    // Stops what talks to the services (tokens, push channel, timers), keeping the data shown.
    void stopSession();
    // A connection that failed for a reason other than the session: offline, tried again later.
    void scheduleReconnect(const QString &why);
    // Works out connectionStatus, loginPageShown and sessionEnded again.
    void updateConnection();
    // Puts the chosen channels' rows in the chat list, up to date with the channels (channelAsChat).
    void syncChannelsInChats();
    // Writes the chats for the atom launcher's `ot` (chatrows.h) to <cache>/chats.tsv, when changed.
    void writeChatRows();
    // Chats the service will not let us use (see chatexclusions.h): hidden here, or read for good because we are not in them.
    // false = the chat is not to be listed.
    bool applyExclusions(ConversationItem &it);
    void markNotMember(const QString &id);
    // Asks the service once about each unread chat, quietly, one after the other: a chat we are no longer in answers 403 and is
    // then read for good, without the user having to open it.
    void probeUnreadChats(const QVector<ConversationItem> &items);
    void probeNext();
    void hideLocally(const QString &id);
    void handleSelf(const QJsonObject &props);
    void handleConversations(const QJsonArray &arr, bool incremental);
    void handleMessages(const QString &conversationId, const QJsonArray &arr, bool older);
    void refreshThread();
    void handleCalendar(const QJsonArray &events);
    void scheduleReminders(const QVector<CalendarEvent> &events);
    QSet<QString> m_reminded;
    void pollPresence();
    void pollOwnPresence(); // just our own status, for after an activity change
    // First poll now, then every minute (a second call only polls again).
    void startPresencePolling();
    void presenceToken(std::function<void(const QString &)> cb);
    void updateActivity();
    void handlePresence(const QJsonArray &list);
    void handleEvent(const QJsonObject &event);
    QString selfMri() const { return QStringLiteral("8:") + m_selfSkypeName; }
    // Who we are and who the others are, for the parsers in chatparser.h.
    ChatParser::SelfContext selfContext() const { return {m_selfSkypeName, m_people, m_chatMembers}; }
    void loadPeople();
    // The organization's own emoji, once per session (customEmojiFetched; main.cpp hands them to the picker).
    void loadCustomEmoji();
    // The open channel's team roster, once per session (m_teamMembers).
    void fetchTeamMembers();
    void handleThreadMembers(const QString &teamId, const QJsonObject &response);
    void handleChatsAndTeams(const QJsonObject &summary);
    void handleProfiles(const QJsonArray &profiles);
    void applyMemberTitles();
    void markCurrentRead();
    // The unread Activity entries `which` picks, read: in Teams (each entry's own "isread") and here.
    void markActivityItemsRead(const std::function<bool(const ActivityItem &)> &which);
    bool isUnread(const QString &id) const;
    void parseTeams(const QJsonArray &teams);
    void handleActivity(const QJsonArray &arr);
    // Local cache (chats, channels, people, recent messages): instant start, offline reading.
    QString cacheDir() const;
    void saveStateCache();
    void loadStateCache();
    // A conversation opened shows its newest messages from the database (messagestore.h): a chat's
    // newest 100, a channel's newest 40 posts with their replies; scrolling up offline reads older
    // pages from it. True when it had any.
    static constexpr int kOpenMessages = 100;
    static constexpr int kOpenPosts = 40;
    static constexpr int kOlderMessages = 50;
    static constexpr int kOlderPosts = 20;
    bool loadMessagesCache(const QString &conversationId);
    // Offline, an older page from the database instead of the service.
    // online: the conversation is kept whole that far back (HistoryState), so the store answers.
    void loadOlderFromStore(bool online = false);
    bool storeCoversOlder() const;
    static QString storePath();
    QTimer m_cacheSaveTimer;
    ChatExclusions m_exclusions;
    QStringList m_probeQueue;
    QSet<QString> m_probed;  // asked this session
    QSet<QString> m_probing; // asked, no answer yet: errors about these are not shown
    bool m_messagesFromCache = false;
    void scheduleSync();
    void sync();
    void notifyNewMessage(const ConversationItem &conv);

    OAuth m_oauth;
    TeamsClient m_client;
    QTimer m_skypeRenewTimer;
    QTimer m_reconnectTimer;
    QTimer m_chatRowsTimer; // the chats file follows the list, a second after it changed
    QString m_chatRowsWritten;
    QStringList m_channelsInChats;
    QHash<QString, QString> m_channelPreviews; // a channel's last message, from the conversation list
    int m_reconnectAttempts = 0;
    bool m_offline = false;         // the last try to connect failed; another is scheduled
    bool m_sessionEnded = false;    // the session ended while the app ran: the list stays, a banner asks to sign in
    bool m_listLoaded = false;      // the chat list has been fetched since the connection came up
    bool m_currentNeedsFetch = false; // a chat opened before the connection: its messages are fetched once connected
    QString m_connectionStatus;
    bool m_loginPageShown = false;
    QTimer m_syncTimer;
    qint64 m_lastSyncMs = 0; // newest activity seen, for incremental sync
    using Person = ChatParser::Person;
    // Profile card: {mri, name, email, jobTitle, department, presence}
    Q_INVOKABLE QVariantMap personInfo(const QString &mri) const;
    // Opens (or creates) the one-to-one chat with this person.
    Q_INVOKABLE void openChatWith(const QString &mri) { startChatWith(mri, m_people.value(mri).displayName); }
    QHash<QString, QStringList> m_chatMembers; // conversation id -> MRIs of the other members
    QHash<QString, QStringList> m_teamMembers; // team thread id -> MRIs of its roster but me (a channel's @mentions)
    QSet<QString> m_teamMembersAsked;          // teams whose roster was asked for this session
    QHash<QString, Person> m_people;          // MRI -> names
    ConversationModel m_conversations;
    ConversationFilter m_filteredConversations;
    bool m_awayFromNewest = false;
    bool m_jumping = false; // inside jumpToMessage: no older or newer page
    static constexpr int kJumpMessages = 40; // on each side of the message jumped to (posts: half)
    void showNewest();
    MessageModel m_chatHits;
    int m_chatHitCount = 0;
    static constexpr int kChatHits = 500;
    void runChatSearch();
    QString m_chatFilter;
    bool m_unreadOnly = false;
    ChannelModel m_channels;
    ActivityModel m_activity;
    QSet<QString> m_channelIds;
    MessageModel m_messages;
    MessageModel m_thread;
    QString m_currentThreadId;
    QHash<QString, QVector<MessageItem>> m_replies; // channel post id -> replies, newest first
    qint64 m_oldestLoadedMs = 0;  // oldest message of any type loaded, for the next history page
    bool m_hasMoreHistory = false;
    bool m_loadingOlder = false;
    int m_autoFillPages = 0;
    int m_peopleRetries = 0;
    int m_syncTicks = 0;
    QHash<QString, QString> m_presence; // MRI -> availability
    QTimer m_presenceTimer;
    int m_presenceRevision = 0;
    QHash<QString, qint64> m_lastTypingSent; // conversation -> ms
    QVariantList m_peopleResults;
    QString m_pendingChatTitle;  // name for the chat being created
    Trouter m_trouter;
    QTimer m_eventSync;     // coalesces pushed events into one sync
    QTimer m_typingExpire;
    QString m_typingText;
    bool m_uploading = false;
    FileUploader m_files;
    double m_uploadProgress = 0;
    struct QueuedFile { QUrl file; QString conversationId; QString replyTo; };
    QList<QueuedFile> m_fileQueue;  // files waiting for the one being uploaded
    bool m_fileSending = false;     // an upload was started and has not ended yet
    void startNextFile();
    QString m_uploadConversation;  // where the file being uploaded goes
    QString m_uploadReplyTo;
    NetworkAccess m_downloads; // the network, or the showcase's answers (showcase.h)
    bool m_downloading = false;
    NativeCall m_nativeCall;
    bool m_cameraWhenConnected = false;
    bool m_peopleLoaded = false;
    std::unique_ptr<MessageStore> m_store; // every message fetched, and search over them
    std::unique_ptr<HistoryCrawler> m_crawler; // "Keep full history"
    QVariantList m_messageResults;
    QStringList m_indexQueue;
    QString m_searchQuery;
    QTimer m_indexTimeout;
    bool m_indexedAll = false;
    void indexNext();
    void runSearch();
    QString m_activityFilter;
    QVector<ActivityItem> m_allActivity;
    QSet<QString> m_knownActivity;   // ids seen: a new unread one is notified
    bool m_activityLoaded = false;
    PendingQuote m_quote, m_threadQuote;
    bool doNotDisturb() const { return m_presence.value(selfMri()) == QLatin1String("DoNotDisturb"); }
    // The pending quote of the chat or of the thread, as HTML to put before the text; it is used up.
    // `properties` (the message's) gets Teams' qtdMsgs naming the quoted message.
    QString takeQuote(bool thread, QJsonObject *properties);
    // Ctrl+F's filter cleared (the chat shows its messages again), when there is one.
    void closeChatSearch();
    ScreenCastPortal m_screenCast;
    // The desktop notifications: omawarp's sender (Omarchy's helper) and OmaTeams' cards. A run that
    // keeps nothing (a screenshot, the demo, a showcase: WindowState::setKeeping(false)) only records
    // its cards, so made-up chats never reach the desktop.
    std::unique_ptr<CardSender> m_cardSender{WindowState::keeping() ? std::unique_ptr<CardSender>(new HelperSender)
                                                                    : std::unique_ptr<CardSender>(new RecordingSender)};
    Notifier m_notifier{m_cardSender.get(), QCoreApplication::applicationFilePath()};
    // A person's cached photo as a local file, for a card; "" when it is not downloaded yet.
    QString notificationPicture(const QString &mri);
    bool m_declinedHere = false; // the ringing call was declined in this window or from its card
    void notifyDownloaded(const QString &path);
    // A finished download's file, opened or shown in its folder, when it is one: a file in the
    // Downloads folder.
    void openDownload(const QString &path, bool folder);
    bool m_systemIdle = false; // no keyboard or mouse input on the desktop for a while (KIdleTime)
    int m_idleTimeoutId = 0;
    bool m_reportedActive = false;
    int m_unreadCount = 0;
    // The typed text as HTML (Markdown) with each "@Name" as Teams' mention, and properties.mentions with the MRIs.
    QString mentionsHtml(const QString &text, const QVariantList &mentions, QJsonObject *properties) const;
    int m_lastPictureMessage = 0;
    CalendarModel m_calendar;
    AvatarCache m_avatars;
    QTimer m_avatarBatch;  // many pictures arrive together: one refresh for a batch
    int m_avatarRevision = 0;
    MediaCache m_media;
    QTimer m_mediaBatch;
    int m_mediaRevision = 0;
    QDateTime m_calendarFrom;
    QString m_calendarTitle;
    int m_calendarWeekOffset = 0;
    State m_state = State::Starting;
    QString m_status;
    QString m_error;
    QString m_userCode;
    QString m_verificationUrl;
    QString m_currentConversationId;
    QString m_currentConversationTitle;
    QString m_selfSkypeName;
    QString m_selfDisplayName;
    QString m_selfUpn;
};
