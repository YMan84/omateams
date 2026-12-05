import QtQuick

// A stand-in for Backend in tst_window: every property, signal and method the window uses, with
// the app's real list models set from C++ and made-up people in them. It talks to nothing; what
// the window asks of it is written to `calls`.
QtObject {
    id: fake

    // Backend.State: Starting, SignedOut, WaitingForCode, Connecting, Connected
    property int state: 4
    property string statusMessage: ""
    property string errorMessage: ""
    property string userCode: ""
    property string verificationUrl: ""
    property string connectionStatus: ""
    property bool loginPageShown: false
    property bool sessionEnded: false
    property var channelsInChats: []

    property var conversations: null
    property var filteredConversations: null
    property var channels: null
    property var activity: null
    property var messages: null
    property var chatHits: null
    property int chatHitCount: 0
    property bool fullHistoryComplete: false
    property bool awayFromNewest: false
    signal jumpedTo(string messageId, string threadId, string replyId)
    // A reply ("r…") jumps to its post "m5" with the thread open on it, as Backend does.
    function jumpToMessage(id) {
        record("jump:" + id)
        chatFilter = ""
        awayFromNewest = true
        if (id.startsWith("r")) { openThread("m5"); jumpedTo("m5", "m5", id) } else jumpedTo(id, "", "")
    }
    // A click on a reply's quote: as Backend, quoteNotKept when the message is not saved (quoteKept false).
    property bool quoteKept: true
    signal quoteNotKept()
    function jumpToQuote(id, fromThread) {
        record("quoteJump:" + id + ":" + fromThread)
        if (!quoteKept) { quoteNotKept(); return false }
        return true
    }
    function loadNewer() { record("loadNewer") }
    // As Backend: every chat and channel, newest first (goToTargets in models.h); `goToNew` are chats
    // that came after, put first.
    property var goToNew: []
    function goToTargets() {
        return goToNew.concat([{ id: "19:falcon@thread.v2", name: "Project Falcon", detail: "Group chat", glyph: "chats" },
                { id: "19:ada@unq.gbl.spaces", name: "Ada Lovelace", detail: "Chat", glyph: "person" },
                { id: "19:releases@thread.tacv2", name: "Engineering › Releases", detail: "Channel", glyph: "teams" }])
    }
    function jumpToNewest() { record("jumpToNewest"); awayFromNewest = false }
    property var thread: null
    property var calendar: null
    property int activityUnread: 2
    property int unreadCount: 3

    property string currentConversationId: ""
    property string currentConversationTitle: ""
    property bool currentIsChannel: false
    property bool currentChatRemoved: false
    property string currentThreadId: ""
    property var currentMembers: [{ name: "Ada Lovelace", mri: "8:orgid:ada" }, { name: "Grace Hopper", mri: "8:orgid:grace" }]
    property string chatFilter: ""
    property bool hasMoreHistory: false
    property bool loadingOlder: false
    property bool keepFullHistory: false
    property string fullHistoryStatus: ""
    function setKeepFullHistory(keep) {
        record("keepFullHistory:" + keep)
        keepFullHistory = keep
        fullHistoryStatus = keep ? "Keeping full history: back to 3 March 2024" : ""
    }
    property string typingText: ""
    property string quoteWho: ""
    property string quoteText: ""
    property string threadQuoteWho: ""
    property string threadQuoteText: ""

    property string selfDisplayName: "Sam Example"
    property string selfMriValue: "8:orgid:self"
    property bool unreadOnly: false
    property string activityFilter: ""
    property string startTab: ""
    property var messageResults: []
    property bool indexing: false
    property var peopleResults: []
    property string calendarTitle: "Week of 30 November"
    property int calendarWeekOffset: 0

    property int avatarRevision: 0
    property int mediaRevision: 0
    property int presenceRevision: 0
    property bool realtime: true
    property bool uploading: false
    property bool downloading: false
    property real uploadProgress: -1
    // The local file the made-up pictures are served from, set by the test.
    property string pictureFile: ""

    property string nativeCallState: ""
    property bool nativeCallActive: false
    property bool nativeCallIncoming: false
    property bool cameraOn: false
    property bool remoteVideo: false
    property bool sharingOn: false
    property bool remoteShare: false
    property bool canNativeCall: true
    property string callChatId: ""
    property string callChatTitle: ""

    property var calls: []
    function record(what) { calls = calls.concat([what]) }

    // The real Backend's notify signals that are not named after one property.
    signal currentThreadChanged()
    signal nativeCallChanged()
    signal openConversationRequested(string id)
    signal connectionChanged()
    onConnectionStatusChanged: connectionChanged()
    onLoginPageShownChanged: connectionChanged()
    onSessionEndedChanged: connectionChanged()

    readonly property var presences: ({ "8:orgid:ada": "Available", "8:orgid:grace": "Busy", "8:orgid:alan": "Away",
                                       "8:orgid:self": "Available", "8:orgid:linus": "DoNotDisturb" })
    function presenceOf(mri) { return presences[mri] || "" }
    function avatarUrl(mri) { return "" }
    // A ".gif" stands for a GIF the media cache found (the animated emoji's file).
    function mediaUrl(remote) { return remote.endsWith(".gif") && animatedFile !== "" ? animatedFile : pictureFile }
    function mediaAnimated(remote) { return remote.endsWith(".gif") && animatedFile !== "" }
    // As MediaCache::sizeOf: the picture file's size, unknown (0 × 0) unless a test sets it.
    property size pictureSize: Qt.size(0, 0)
    function mediaSize(remote) { return pictureSize }
    // The animated version, a GIF, when the test sets one.
    property string animatedFile: ""
    function reactionPicture(key, animated) { return key.indexOf(";") < 0 ? "" : (animated && animatedFile !== "" ? animatedFile : pictureFile) }
    function personInfo(mri) { return { name: "Ada Lovelace", jobTitle: "Analyst", department: "Engines", email: "ada@example.com" } }

    signal currentConversationChanged()
    function selectConversation(id, title) {
        record("select:" + id)
        if (currentThreadId !== "") closeThread()
        currentConversationId = id
        currentConversationTitle = title || id
        currentIsChannel = id.indexOf("thread.tacv2") >= 0
        currentConversationChanged()
    }
    readonly property var known: ["19:falcon@thread.v2", "19:general@thread.tacv2", "19:releases@thread.tacv2"]
    function hasConversation(id) { return known.indexOf(id) >= 0 }
    function openThread(postId) { record("thread:" + postId); currentThreadId = postId; currentThreadChanged() }
    function closeThread() { record("closeThread"); currentThreadId = ""; currentThreadChanged() }
    function setConversationFilter(text) { record("filter:" + text) }
    function searchMessages(text) {}
    function searchPeople(text) {}
    function loadCalendarWeek(offset) { calendarWeekOffset = offset }
    function loadOlder() { record("loadOlder") }
    function userTyping() {}
    function refresh() { record("refresh") }
    function logout() { record("logout") }
    function startLogin() { record("startLogin") }
    function cancelLogin() { record("cancelLogin") }
    function copyToClipboard(text) { record("copy:" + text) }
    function setMyAvailability(a) { record("availability:" + a) }
    function setStatusMessage(m) { record("status:" + m) }
    function startNativeTestCall() {}
    function startNativeCall() {}
    function startNativeVideoCall() {}
    property string agentError: ""
    function askAgent(command) { record("askAgent:" + command); return agentError }
    function acceptNativeCall() {}
    function rejectNativeCall() {}
    function hangUpNativeCall() {}
    // As Backend: the entry read in its model (the window test hands in the real ActivityModel).
    function markActivityItemRead(id) { record("activityRead:" + id); activityReadRequested(id) }
    signal activityReadRequested(string id)
    // As Backend: read in place, then the jump; "missing" stands for a message the database lacks.
    function openActivityItem(id) {
        record("openActivity:" + id)
        activityReadRequested(id)
        if (id === "missing") jumpMissed(); else jumpedTo("m1", "", "")
    }
    signal jumpMissed()
    function dismissNativeCallState() { record("dismissCallState"); nativeCallState = "" }
    function muteNativeCall(m) {}
    function setCameraEnabled(on) {}
    function startScreenShare() {}
    function stopScreenShare() {}
    function setVideoSinks(a, b, c) {}
    function pinChat(id, on) { record("pin:" + id) }
    function setChannelInChats(id, shown) {
        record((shown ? "inChats:" : "outOfChats:") + id)
        channelsInChats = shown ? channelsInChats.concat([id]) : channelsInChats.filter(c => c !== id)
    }
    function muteChat(id, on) {}
    function hideChat(id) {}
    function renameChat(id, title) { record("rename:" + id + "=" + title) }
    function leaveChat(id) {}
    function addMembers(id, mris) {}
    function startChatWith(mri, name) {}
    function openChatWith(mri) {}
    function markActivityRead() {}
    function joinMeeting(url) {}
    function sendMessage(text) { record("send:" + text) }
    function sendReply(text) { record("reply:" + text) }
    function sendMessageWithMentions(text, mentions, inThread) { record("send:" + text) }
    function sendAttachments(urls, inThread) {}
    signal picturesMessageDone(int id, bool sent)
    function sendWithPictures(text, mentions, pictures, inThread) { return 0 }
    function clipboardHasImage() { return false }
    function stageClipboardImage() { return "" }
    function toggleReaction(id, key) { record("react:" + id + ":" + key) }
    function setQuote(id) { record("quote:" + id); quoteWho = "Ada Lovelace"; quoteText = "The engine might compose elaborate pieces of music." }
    function clearQuote() { quoteWho = ""; quoteText = "" }
    function setThreadQuote(id) { record("threadQuote:" + id); threadQuoteWho = "Grace Hopper"; threadQuoteText = "Shipped it." }
    function clearThreadQuote() { threadQuoteWho = ""; threadQuoteText = "" }
    function editMessage(id, text) { record("edit:" + id + "=" + text) }
    function deleteMessage(id) { record("delete:" + id) }
    function downloadFile(file) {}
    function saveImage(url) {}
    function mediaDevices(kind) { return [{ id: "", name: "System default" }] }
    function selectedDevice(kind) { return "" }
    function selectDevice(kind, id) {}
    function createMeeting(subject, start, end, attendees) {}
}
