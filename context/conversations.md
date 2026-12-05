# Conversations

The chat list in the left column: chats and channels as rows, how Teams' JSON becomes those rows, what pinned, muted, hidden and unread mean, the chats we can no longer use, the saved list that makes the window open on something, the search behind the button, and reopening the conversation that was open last. The messages inside a conversation are `context/messages.md`; where the list data comes from over the network is `context/connection.md`.

## Files

- `native/src/models.h`, `native/src/models.cpp`: `ConversationModel` (the rows), `ConversationFilter` (title search and unread only), `ChannelModel` (the Teams tab).
- `native/src/chatparser.h`, `native/src/chatparser.cpp`: `parseConversation`, `titleFromMembers`, `parseChannels`, `channelAsChat`.
- `native/src/chatexclusions.h`, `native/src/chatexclusions.cpp`: `ChatExclusions`, the chats the service will not let us use.
- `native/src/statecache.h`, `native/src/statecache.cpp`: the JSON of the saved list; `Backend::saveStateCache` and `loadStateCache` in `native/src/backend.cpp` write and read it.
- `native/qml/ConversationsPage.qml`: the whole left column (the tabs at the top, the search field under them, `ChatRow`, the five lists: chats, channels, calendar, activity and message results, and at the bottom the bar: me and my status, new chat, search, refresh and the menu, whose two menus open above it; `footerHeight` lifts the connection status in `Main.qml` above it); `native/qml/Main.qml`: `restoreLastOpen`.

## Rows

`ConversationItem` (`native/src/models.h`) is one row. `ConversationModel` keeps its rows sorted, pinned chats first and each group newest first: `setItems` sorts a whole list and `upsert` takes a row out and puts it back at its sorted place. `setFlags` (pinned, muted) goes through `upsert`, so a pin or unpin moves the row; `setUnread`, `setNotMember`, `setTitle` and `setPeer` change one row in place. `Backend::filteredConversations()` is the model through `ConversationFilter`, drawn by `ChatRow` in `ConversationsPage.qml` with the presence ring of `peerMri` (`context/presence-and-activity.md`). A right click or a long press opens the row's menu. `Backend::unreadCount()` counts unread rows for the tab, the tray and the badge.

## Parsing

`ChatParser::parseConversation` turns one entry of the conversation list into a row and says whether the last message came from somebody else. It drops system conversations (ids starting `48:`, except `48:notes`, shown as "Personal notes") and chats whose `hidden` property is true. The preview is the last message's text (`parseContent`), with the sender's name in group chats, or the file name, or "Picture". A chat is unread when the last message is a chat message from somebody else and its id is greater than the id in `consumptionhorizon` (message ids grow with time). The open chat is marked read while the window is in front (`markCurrentRead`, which also marks it read in Teams).

Titles: the thread's topic when there is one (`hasTopic`); otherwise `titleFromMembers` builds one from the other members' names (`m_chatMembers` from the chats-and-teams summary, `m_people` from the profiles). While the names are unknown a placeholder shows (a one-to-one chat takes the last sender's name); `Backend::applyMemberTitles` replaces it when the profiles arrive, and an incremental update whose last message is ours keeps the title already known.

## Channels

`ChannelModel` holds the channels of all the user's teams for the Teams tab, grouped by team. `ChatParser::parseChannels` leaves out archived or deleted teams and channels and channels the user is not a member of, and orders each team General first, then by name. A channel's unread mark and last activity come from the conversation list (`ChannelModel::updateActivity`), and a channel's conversation never becomes an ordinary row: while parsing, ids in `m_channelIds` go to `ChannelModel` and `m_channelPreviews` instead.

A channel can also be shown among the chats (`channels-among-chats`), chosen from its right-click menu in the Teams tab and kept in `QSettings` (`chatList/channels`, `Backend::setChannelInChats`). `Backend::syncChannelsInChats` keeps one pinned row per chosen channel up to date from `ChatParser::channelAsChat` (type `channel`, titled "Team › Channel"). It runs on every change of `ChannelModel` and replaces only a row that actually changed, since an upsert moves it.

## Pinned, muted, hidden

Pin and mute are the conversation properties `favorite` and `alerts`, set through `TeamsClient::setConversationProperty` and shown at once (`Backend::pinChat`, `muteChat`). Hide (`Backend::hideChat`) removes the row at once and sets `hidden`; the next list leaves the chat out. The service refuses `hidden` for some chats with a 400 "Conversation property is not allowed", and then the chat is hidden on this computer instead (`chats-we-cannot-use`): `ChatExclusions::hide` stores the chat's last activity and `isHidden` keeps it out of the list until a newer message arrives.

A 403 not-a-member answer to the same request is not a refused hide: `ChatExclusions::classifyError` checks for not-a-member first, so the chat is only marked not-a-member (below). Its row is already gone, and it comes back flagged at the next full list, where "Remove from the list" hides it here.

## Chats we can no longer use

When the service answers a chat's messages or read markers with 403 `AclCheckFailed`, `ChatExclusions::classifyError` says `NotMember` and `Backend::markNotMember` records it. From then on the row is flagged (`notMember`, never unread, see `applyExclusions`), the chat is not fetched or marked read, its message box is disabled, and opening it shows a banner with "Remove from the list", which hides it here. Such a chat's unread mark could never clear, so after each full list `Backend::probeUnreadChats` quietly fetches the read markers of the unread chats `ChatExclusions::chatsToProbe` picks (no channels, not the open chat, a capped number spaced apart); read marker errors are logged and not shown. Both sets, not-a-member and hidden here, are saved with the list (`exclusions`) and applied when it is loaded.

## The saved list

`Backend::saveStateCache` writes `state.json` in `<cache>/state/` a few seconds after the last of its triggers (`m_cacheSaveTimer`): a full conversation list arriving, profiles arriving, a presence change, our own status change, a chat becoming not-a-member, a chat hidden here. It holds everything the start-up window shows: who we are, the rows with their pins and mutes (`StateCache::conversationToJson`), people, chat members, channels, the exclusions and everyone's last known presence. `loadStateCache` runs in the `Backend` constructor, so the window opens on the list as it was and the live data replaces it without anything moving (`cache-what-the-list-shows`, `start-from-cache`). It is written only while `Connected`, and signing out deletes the folder. `StateCache::readMessagesFile` survives only for the one-time import of the old per-conversation message files (`context/message-store.md`); `StateCache::cacheFileName`, their name scheme, is now called only by tests.

## Search behind the button

The search button (or Ctrl+K, `Main.qml`'s `focusSearch`) shows a field above the chat list (`chat-search-behind-button`); closing it empties it, so the list is never filtered by words out of sight. Typing filters the rows by title (`Backend::setConversationFilter`, `ConversationFilter`) and, after a short pause, runs `Backend::searchMessages`. The column shows the message results by default and the title-filtered list under "Chats". The results are `Backend::runSearch` over the whole database (`MessageStore::search`, newest first, capped), and a row opens its conversation. The first search of a session also fetches the newest page of every chat not yet in the database, one at a time with a timeout each (channels, the open chat and `19:meeting_` chats are skipped). The unread-only filter (`ConversationFilter::setUnreadOnly`) shares the row.

## Reopening the last conversation

`Main.qml` stores the open conversation and thread in `preferences.lastConversation` and `lastThread` whenever they change, and `restoreLastOpen` selects them at start-up from the saved list, before the connection is up (`reopen-last-conversation`). A conversation the app no longer knows (`Backend::hasConversation`: left, hidden) is not reopened. The messages show from the database and are fetched once the list is in (`m_currentNeedsFetch`).

## Known gaps

- Pinning or muting does not itself start a save of `state.json`; it is written with the next trigger listed above.
- A message result opens its conversation at the newest messages, not at the message; only Ctrl+F inside a chat has "Show in chat" (`context/message-store.md`).
- Hiding a chat we turn out not to be in does not stick the first time: the service's 403 only marks it not-a-member, and it returns flagged at the next full list (Pinned, muted, hidden).
- `state.json` and `chats.tsv` are written with default permissions (644, in 755 folders), unlike the message database (600), so only the home folder's own mode keeps other users out.
