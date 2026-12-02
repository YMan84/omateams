# Conversations

The chat list in the left column: chats and channels as rows, how Teams' JSON becomes those rows, what pinned, muted, hidden and unread mean, the chats we can no longer use, the saved list that makes the window open on something, the search behind the button, and reopening the conversation that was open last. The messages inside a conversation are `context/messages.md`; where the list data comes from over the network is `context/connection.md`.

## Files

- `native/src/models.h`, `native/src/models.cpp`: `ConversationModel` (the rows), `ConversationFilter` (title search and unread only), `ChannelModel` (the Teams tab).
- `native/src/chatparser.h`, `native/src/chatparser.cpp`: `parseConversation`, `titleFromMembers`, `parseChannels`, `channelAsChat`.
- `native/src/chatexclusions.h`, `native/src/chatexclusions.cpp`: `ChatExclusions`, the chats the service will not let us use.
- `native/src/statecache.h`, `native/src/statecache.cpp`: the JSON of the saved list; `Backend::saveStateCache` and `loadStateCache` in `native/src/backend.cpp` write and read it.
- `native/qml/ConversationsPage.qml`: the whole left column (status, tabs, search, the four lists, `ChatRow`); `native/qml/Main.qml`: `restoreLastOpen`.

## Rows

`ConversationItem` is one row: id, title, type (`oneToOne`, a thread type, or `channel`), preview, `lastActivity`, `lastMessageId`, `unread`, `hasTopic`, `peerMri`, `lastFromMri`, `pinned`, `muted` and `notMember`. `ConversationModel` keeps its rows sorted with pinned chats first and each group newest first; `setItems` sorts a whole list, `upsert` takes a row out and puts it back at its sorted place, and `setFlags`, `setUnread`, `setNotMember`, `setTitle` and `setPeer` change one row in place. `Backend::conversations()` is the model and `filteredConversations()` is the same rows through `ConversationFilter`, which `ChatRow` in `ConversationsPage.qml` draws: picture with the presence ring of `peerMri` (`context/presence-and-activity.md`), title (bold when unread), the pin and mute glyphs, the time, the preview and an unread dot. A right click or a long press opens the row's menu: Pin or Unpin (the `favorite` property), Mute or Unmute (`alerts` false), Hide (`hidden`), and for a group chat Rename, Add people and Leave. `Backend::unreadCount()` counts unread rows for the tab, the tray and the badge.

## Parsing

`ChatParser::parseConversation` turns one entry of the conversation list into a row and says whether the last message came from somebody else. It drops system conversations (ids starting `48:`, except `48:notes`, shown as "Personal notes") and chats whose `hidden` property is true. A chat is one-to-one when its thread properties say `uniquerosterthread` or `OneToOneChat`. The preview is the last message's text (`parseContent`), prefixed with the sender's name in group chats, or a paperclip and the file name, or "Picture". A chat is unread when the last message is a chat message from somebody else and its id is greater than the id in `consumptionhorizon` (message ids grow with time). The open chat is marked read while the window is in front (`Backend::handleConversations`, `markCurrentRead`, which also marks it read in Teams).

Titles: the thread's topic when there is one (`hasTopic`); otherwise `titleFromMembers` builds it from the other members' names, which come from the chats-and-teams summary (`m_chatMembers`) and the profiles (`m_people`): the full name for a one-to-one chat, given names joined with "and" up to three people, and "A, B, +N" beyond. While the names are unknown a one-to-one chat takes the last sender's display name, then "Chat" or "Group chat"; `Backend::applyMemberTitles` replaces those when the profiles arrive (chats with a topic are left alone), and an incremental update whose last message is ours keeps the title already known.

## Channels

`ChannelModel` holds the channels of all the user's teams for the Teams tab, grouped by team (`section.property: "team"`). `ChatParser::parseChannels` leaves out archived or deleted teams and channels and channels the user is not a member of, and orders each team General first, then by name. A channel's unread mark and last activity come from the conversation list (`ChannelModel::updateActivity`), not from the teams summary alone, and the channel's conversations never become ordinary rows: while parsing, ids in `m_channelIds` go to `ChannelModel` and `m_channelPreviews` instead.

A channel can also be shown among the chats (`channels-among-chats`): right click it in the Teams tab and choose "Show in Chat list". The choice is the list `chatList/channels` in `QSettings` (`Backend::setChannelInChats`, `channelsInChats`), and `Backend::syncChannelsInChats` keeps one row per chosen channel up to date, from `ChatParser::channelAsChat`: type `channel`, titled "Team › Channel", pinned (so it sits with the pins), with the channel's time, unread mark and last preview. It runs on every change of `ChannelModel`, and only replaces a row that actually changed, since an upsert moves it. Such a row's menu has only "Remove from Chat list"; its picture is the team's initial.

## Pinned, muted, hidden

Pin and mute are properties of the conversation set through `TeamsClient::setConversationProperty` and shown at once (`Backend::pinChat`, `muteChat`). Hide removes the row at once and sets `hidden`; the next list leaves it out. The service refuses `hidden` for some chats (400 "Conversation property is not allowed", or 403 for a chat we are not in), and then the chat is hidden on this computer instead (`chats-we-cannot-use`): `ChatExclusions::hide` stores the chat's last activity and `isHidden` keeps it out of the list until a message newer than that arrives.

## Chats we can no longer use

When the service answers a chat's messages or read markers with 403 `AclCheckFailed` ("is not a member of the roster"), `ChatExclusions::classifyError` says `NotMember` and `Backend::markNotMember` records it. From then on the row is flagged (`notMember`, never unread, see `applyExclusions`), the chat is not fetched or marked read, and opening it shows a banner "You are no longer a member of this chat" with "Remove from the list", which hides it here, and the message box is disabled. Such a chat's unread mark could never clear, so after each full list `Backend::probeUnreadChats` asks once about each unread chat (not channels, not the open chat, at most 20, one every 300 ms, `ChatExclusions::chatsToProbe`) by fetching its read markers, quietly; read marker errors are logged and not shown (`ErrorAction::Quiet`). Both sets are saved with the list (`exclusions`) and applied when it is loaded.

## The saved list

`Backend::saveStateCache` writes `state.json` in the cache folder (`<cache>/state/`, version 1) three seconds after the last of its triggers (`m_cacheSaveTimer`): a full conversation list arriving, profiles arriving, a presence change, our own status change, a chat becoming not-a-member, a chat hidden here. It keeps our own MRI and name, the rows (`StateCache::conversationToJson`, including `pinned` and `muted`), the people, each chat's members, the channels, the exclusions and everyone's last known presence (`presenceToJson`). `loadStateCache` runs in the `Backend` constructor, so the window opens on the list, with the right order, pins, mutes and presence rings, and the live data replaces it without anything moving (`cache-what-the-list-shows`, `start-from-cache`). Only while `Connected` is it written. Signing out deletes the folder (`logout`). The same file name scheme (`StateCache::cacheFileName`) and `readMessagesFile` survive only to import the old per-conversation message files into the database once (`context/message-store.md`).

## Search behind the button

The search button (or Ctrl+K, `Main.qml` `focusSearch`) shows a field above the chat list (`chat-search-behind-button`); closing it empties it, so the list is never filtered by words out of sight. Typing does two things: `Backend::setConversationFilter` filters the rows by title (`ConversationFilter` on `TitleRole`, fixed string, case-insensitive), and after 300 ms `Backend::searchMessages` runs. By default the column shows message results (the "Messages" toggle, from one typed character); "Chats" switches to the title-filtered list. The results are `Backend::runSearch` over the whole database (`MessageStore::search`, newest first, 100 at most, each with the chat's or channel's title) and a row opens that conversation. The first search of a session also fetches the newest page of every chat not yet in the database, one at a time with an 8 second timeout each (channels, the open chat and `19:meeting_` chats are skipped), with a spinner and "reading the other chats…". The unread-only filter (`ConversationFilter::setUnreadOnly`) shares the row.

## Reopening the last conversation

`Main.qml` stores the open conversation and thread in `preferences.lastConversation` and `lastThread` (`QSettings` keys `session/conversation` and `session/thread`) whenever they change, and `restoreLastOpen` selects them at start-up from the saved list, before the connection is up (`reopen-last-conversation`). A conversation the app no longer knows (`Backend::hasConversation`: left, hidden) is not reopened. The messages show from the database and are fetched once the list is in (`m_currentNeedsFetch`).

## Known gaps

- Pinning or muting does not itself start a save of `state.json`; it is written with the next trigger listed above.
- A message result opens its conversation at the newest messages, not at the message; only Ctrl+F inside a chat has "Show in chat" (`context/message-store.md`).
- A channel's members are not kept (`m_chatMembers` holds chats only), so there is no @mention list in a channel (`context/messages.md`).
- `state/state.json` (chat titles and last-message previews, people, presence) is written with the default permissions (644 in a 755 folder), so other users of the machine can read it, unlike the message database (600).
