# Messages

Messages from Teams to the screen and back: how a page of the chat service's JSON becomes `MessageItem`s, how Teams' HTML becomes the text and rich text a bubble draws, how what is typed becomes the HTML Teams expects, how the list models merge new, older and reordered messages, how channel posts and their replies are kept apart, and the pieces that draw and write them (chat page, bubble, thread page, message box, picture viewer). Where messages are stored and searched is `context/message-store.md`; reactions and the emoji picker are `context/emoji-and-reactions.md`.

## Files

- `native/src/chatparser.cpp`: `parseMessages`, `splitChannelMessages`; `native/src/content.cpp`: `parseContent`, `textToHtml`, `codeBlockHtml`, `htmlToMarkdown`, `linkify`, `parseFiles` (pure functions, `native/tests/tst_content.cpp`).
- `native/src/models.cpp`: `MessageModel` (`setItems`, `merge`, `appendOlder`, `setActivity`, `keepActivityOrder`), used three times by `Backend`: `messages`, `thread` and `chatHits`.
- `native/qml/ChatPage.qml`, `native/qml/MessageBubble.qml`, `native/qml/ThreadPage.qml`: the open conversation, one message, a channel thread.
- `native/qml/Composer.qml`, `native/src/markdownhighlighter.cpp`, `native/src/fileuploader.cpp`: the message box, its coloring, file sending through Graph.
- `native/src/mediacache.cpp`, `native/qml/ImageViewer.qml`: pictures in messages and the full-screen viewer.

## From Teams to the screen

`ChatParser::parseMessages` reads a page of the chat service. It keeps only chat messages (`isChatMessage`; typing, call events and thread changes are not shown) that have text, a picture or a file, and gives each its content (`Content::parseContent` for rich text), files (`parseFiles`), reactions (`context/emoji-and-reactions.md`), marks, `rootId` and time. A deleted message shows "This message was deleted." and drops its pictures and files. The page comes back ordered by when each message was written, newest first, ties by id, not in the service's order, which is by last change (`messages-in-written-order`); `oldestRaw` is the earliest time seen including system events, for paging the next older page.

`parseContent` turns Teams' HTML into the plain text, the rich text, the picture URLs and the reply quote (Teams' `schema.skype.com/Reply` blockquote). It removes the empty paragraph of Teams' code block (`schema.skype.com/CodeBlockEditor`), turns emoji `<img>` tags into text by their `alt`, and leaves an organization's own emoji in the text as markers (`context/emoji-and-reactions.md`). `sanitizeTeamsHtml` keeps the subset Qt renders, with links for web and mail addresses only; everything else is dropped with its content kept. Without HTML, `linkify` makes web addresses links in escaped text.

## From the screen to Teams

`Content::textToHtml` turns the typed text into the body, reading it as Markdown (`markdown-message-box` lists what is read); everything else is escaped text. A marker must touch its text, single `_` and `*` do not format inside words, code spans are set aside first, and markers that cross each other leave the line as typed. Web addresses go out as links (`setLinksAside`, `restoreLinks`). A fenced block goes through `codeBlockHtml`, Teams' own format: an empty `CodeBlockEditor` paragraph and a `<pre class="language-…">` tied to it by its id, with `plaintext` when the language after the fence is not one of Teams'. `Content::htmlToMarkdown` is the opposite direction.

`Backend::sendMessage` sends the chat's pending quote (`takeQuote`, Teams' `replyQuoteHtml`) plus `textToHtml`; `sendReply` sends the thread's pending quote plus `textToHtml` into the thread (the target is `<channel>;messageid=<post id>`); `editMessage` replaces the body with `textToHtml` of the edit dialog's text. `sendMessageWithMentions` writes `<at id="N">Name</at>` and `properties.mentions` with each MRI, after the quote of the box it was sent from. Pictures are uploaded to the media service and sent as an `AMSImage` message (`TeamsClient::sendImage`, up to `kMaxImageUploadBytes`); other files go through `FileUploader` (below).

## Models

`MessageModel` rows are newest first, shown by a `ListView` with `verticalLayoutDirection: BottomToTop`, so row 0 is at the bottom. `setItems` replaces everything. `merge` takes a fresh newest page: messages not shown yet and not older than the top row go in at the top, and a shown message is updated when its text, edited or deleted mark changed (keeping its reactions, reply count and activity), with its reactions compared on their own. `appendOlder` adds an older page after the oldest row, skipping known ids. `setReadHorizons` and `updateSeen` set the "Seen" line, which only the newest of my messages carries. `Backend::handleMessages` keeps every page in the database first, then picks: older pages append, the first page or a page after a cache load replaces, later pages merge, and while a stretch of old history is shown (`awayFromNewest`) live pages are only kept. A page too short to fill the window (`kMinVisibleMessages`) asks for the next older page, a limited number of times (`kMaxAutoFillPages`).

A channel shows its posts, and replies live in their post's thread. `splitChannelMessages` separates them (a message is a reply when its `rootId` names another message), counts each post's replies and gives it an activity time, the newer of its own time and its newest reply's, and orders the posts by activity, newest first, as Teams does (`channel-post-order-by-activity`). `Backend::handleMessages` does the same for live pages into `m_replies`, calling `setReplyCount` and `setActivity`; `MessageModel::keepActivityOrder` then moves the rows that are out of place with `beginMoveRows`, so the view keeps its place and a post with a new reply moves to the bottom. `orderTime` is the activity for posts and the time otherwise, in `merge` too. `openThread` and `refreshThread` fill `thread` with the replies newest first and the post last; a post not loaded (a thread opened from a search hit) is read from the database.

## The chat page and bubble

`ChatPage.qml` is the header (title, the progress line of `context/message-store.md`, search, call buttons, the ⋮ menu), the message list, the typing line, the banners and the `Composer`. Reaching the oldest row loads older messages, reaching the bottom while away from the newest loads newer ones, and the list stays at the newest message when the box grows. `ThreadPage.qml` is the same list for `backend.thread` with its own `Composer` (`inThread`); both accept dropped files (`DropTarget`).

`MessageBubble.qml` draws one message: my bubble on the right and others' on the left, the sender's picture outside it with availability as a ring (`own-avatar-on-own-messages`, `presence-rings`), a reply's quote as a card above the text, and the reaction chips and, in a channel, the replies chip hanging under its bottom edge. The body is a read-only, selectable `TextEdit` of `richText`; a `<blockquote>` is redrawn as a two-cell table, because Qt only indents one, and `pre` is made to wrap (`teams-quotes-and-code`). Pictures are decoded at display size and a click opens the viewer; a file's Download goes through Graph into the downloads folder. Hovering shows the tools beside the bubble; its ⋮ menu's Reply raises `quoteRequested`, which the chat page sends to `setQuote` and the thread page to `setThreadQuote` (`reply-quote-per-pane`). A double click likes the message, and a search hit shows "Show in chat" or "Show in thread" in place of the replies chip (`context/message-store.md`).

## The message box

`Composer.qml` is a card floating over the bottom of the chat with its buttons inside it and a placeholder naming the chat (`floating-message-box`). It is disabled until the connection is up. A pending quote shows as a closable banner above its own box, the chat's or the thread's; the page drops it when its chat or thread changes (`ChatPage.conversationId`, `ThreadPage.threadKey`), as the box drops its staged files. Enter sends and Shift+Enter adds a line; inside a code block Enter adds a line and Ctrl+Enter always sends. The code button and its shortcut put the selected lines in a fenced block, or start an empty one (`insertCodeBlock`; `inCodeBlock` counts fence lines before the cursor). The text stays plain; `MarkdownHighlighter` colors it as `textToHtml` will send it and recolors on a theme switch (`markdown-message-box`). Typing "@" at a word start lists the chat's members (`backend.currentMembers`) whose names contain what follows; sending with mentions uses `sendMessageWithMentions`.

Files dropped, picked or pasted (a picture in the clipboard is staged as a file in `<cache>/pasted`) wait above the field as chips and go with Enter, after the text; Esc clears them, and another chat or thread drops them. `Backend::sendAttachments` sends pictures inline and the other files one after the other (`m_fileQueue`). `FileUploader` uploads through Microsoft Graph in chunks, to the user's OneDrive folder "Microsoft Teams Chat Files" for a chat or the channel's SharePoint folder for a channel, never overwriting (a taken name is renamed), then the message is sent with the file entry in `properties.files`.

## Pictures

`MediaCache` downloads a picture on first use into `<cache>/media/`, named by the SHA-1 of its URL, a few at a time and up to a size cap (`kMaxParallel`, `kMaxImageBytes`), and the file is good forever; `backend.mediaUrl` returns "" until it is there and `mediaRevision` says when something arrived. Only Microsoft's media hosts get the skype token (`isProtectedImage`), and no redirect can carry it away.

`ImageViewer.qml` shows the message's copy at once and lays Teams' `imgpsh_fullsize` view over it when that is downloaded (`full-resolution-viewer`). One picture pixel is one screen pixel: the natural size is the image size divided by `Screen.devicePixelRatio`, and "fit" never stretches past it. Save takes the full-resolution file when there is one.

## Known gaps

- Edit opens the message's plain text, not `htmlToMarkdown` of its HTML (nothing calls it yet), so editing loses bold, lists and code blocks.
- A message sent with mentions is escaped text with line breaks only: `sendMessageWithMentions` does not use `textToHtml`, so Markdown, code blocks and links in it are not formatted.
- The @mention list is made from `m_chatMembers`, which holds chats only (a channel's members are not kept), so a channel has none.
