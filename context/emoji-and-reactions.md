# Emoji and reactions

Reactions on messages (parsed from Teams, shown as chips, added and removed with an optimistic update), an organization's own emoji as pictures, the one emoji picker of the window, and the list and the learned quick reactions behind it. Where a message is drawn is `context/messages.md`; where the Activity feed's "reacted" entries come from is `context/presence-and-activity.md`.

## Files

- `native/src/content.cpp`: `emojiForKey` (a reaction key to an emoji) and `customEmojiPicture` (an organization's emoji to its picture URL); `native/src/chatparser.cpp`: `parseReactions`.
- `native/src/backend.cpp`: `toggleReaction`, `reactionPicture`, `loadCustomEmoji`; `native/src/teamsclient.cpp`: `setReaction`, `fetchCustomEmoji`; `native/src/main.cpp`: hands `customEmojiFetched` to the catalog.
- `native/qml/MessageBubble.qml`: the reaction chips, the React button, the double click like.
- `native/qml/EmojiPicker.qml`, `native/qml/EmojiCell.qml`; `native/qml/Main.qml`: the one picker (`pickEmoji`, `emojiAnchor`).
- `native/src/emojicatalog.h`, `native/src/emojicatalog.cpp`: `EmojiCatalog`, `EmojiUsage`; `native/data/emoticons.json` and `native/tools/update-emoticons.py`: Teams' emoji list and the script that refreshes it.

## Reactions on a message

Teams keeps reactions as the message property `emotions`: a list of `{key, users: [{mri, time, value}]}`. `ChatParser::parseReactions` turns it into `{key, emoji, count, mine, names}` per reaction, in the order given, skipping one without users. `Content::emojiForKey` gives the emoji: first a table of Teams' named keys (`like`, `heart`, `laugh`, `surprised` and the older Skype names), then keys that start with code points (`1f602_facewithtearsofjoy`), otherwise `:name:` with anything after a `;` removed. The same function words the Activity feed's "reacted … to your message".

`MessageBubble.qml` draws the reactions as chips hanging over the bubble's bottom edge at its left (`reactions-as-chips`): the emoji, a count when more than one, mine framed in the accent, the names in a tooltip. A click on a chip adds or takes back my reaction (`msg.react`), and the last chip, a React glyph, opens the picker, like the React button among the hover tools. A double click on the bubble or its text likes the message (`like()`, which does nothing when my like is already there).

`Backend::toggleReaction(messageId, key)` finds the message in the open conversation's list or the thread, updates the reactions on screen at once in both models (`MessageModel::setReactions`), and sends `TeamsClient::setReaction`: a `PUT` on the message's `emotions` property to add, a `DELETE` with the key to remove. If the request fails, `reactionFailed` fetches the conversation's newest messages and the real state comes back. A reaction is added with a key Teams' other clients show, which is why the picker's keys are the service's (below). Only reactions in the open conversation can be toggled.

## An organization's own emoji

An organization's emoji has the key `name;documentId` (and `itemtype` `CustomEmoji` in a message's HTML). `Content::customEmojiPicture(gateway, key, animated)` is its picture on the region's media gateway (`TeamsClient::mediaGateway`, learned with the skype token), still or animated; it is empty for other keys, without a gateway, or for a document id with odd characters. `Backend::reactionPicture(key, animated)` returns the local file from the media cache, or "" while it downloads (`mediaRevision` says when it is there; `context/messages.md`) (`organization-emoji-pictures`).

Inside message text (`parseContent` keeps the emoji at its place between markers) the bubble swaps `:name:` for a picture a little taller than the text once it is downloaded; text drawn by Qt does not animate, so it shows the first frame. In a reaction chip the picture is an `AnimatedImage` that plays only while the window is in front and visible (`Main.qml` `animate`), so an idle or hidden window draws nothing (`no-idle-redraw`). A reaction whose emoji is `:name:` takes the picture path; the others are text.

The organization's list is fetched once per session after the chat list, beside the people (`Backend::loadCustomEmoji`, `TeamsClient::fetchCustomEmoji`: `GET {teams}/api/csa/api/v1/customemoji/metadata` with the chats-and-teams bearer, OST `docs/spec/custom-emoji.md`; context `custom emoji`, whose errors are only logged). `main.cpp` hands the reply to `EmojiCatalog::setCustomEmojiReply`, and `parseCustomEmoji` keeps the ids of the form `name;documentId`, without the deleted ones, newest first (`organization-emoji-in-reaction-picker`).

## The picker

There is one `EmojiPicker` for the window, in `Main.qml`, opened with `app.pickEmoji(anchor, towardStart, callback, beside)`; the callback gets `(key, emoji)`. `emojiAnchor` is the button it is open at, so that message keeps its hover tools while the picker is open. For reactions (`MessageBubble.pickReaction`) it opens beside the React button, to its right, sets `emojis.withCustom` so the organization's emoji take part (until it closes), and the pick calls `toggleReaction`; for the message box (`Composer.qml`'s emoji button) it opens above the button, and the pick is inserted at the cursor. When there is no room above for the matches, the grid opens below.

It opens as one compact row (`emoji-picker-teams-list`): the five quick reactions (`emojis.quick`) and the search: an empty box as wide as a quick reaction, with no word in it (its accessible name is "Find an emoji"), with the focus. An organization's emoji is drawn in its cell as its still picture (`EmojiCell`'s `custom`, `backend.reactionPicture(key, false)`), its `:name:` until downloaded. Typing widens it to a grid of the matches, shown away from the button while the row stays where it opened. Enter takes the selected emoji (the first at first), the arrow keys move the selection (Left and Right only when the cursor is at the end of the text), Esc closes. It is not modal and closes on a press outside. Every pick counts toward the quick reactions (`emojis.recordUse` in `pick`), and so does a chip clicked to add a reaction.

## The catalog and the quick reactions

`EmojiCatalog` is the context property `emojis` (made in `native/src/main.cpp`). It loads `:/OmaTeams/data/emoticons.json` from the library's resources (`native/data/data.qrc`) when it is made: categories, each a title and rows `[key, emoji, name, keywords]`. As a list model it is the picker's grid: rows of emoji under a header row per category, or, with a query, only the matches without headers, capped at `kMaxMatches`. The organization's emoji (`setCustomEmoji`) follow Teams' list in `m_all` (from `m_standard`) under a "Custom" category, and take part only while `withCustom` is on; their names are split on `-` and `_` into words, so "parrot" finds `party-parrot`, and they are scored with the rest. Every word of a query must match; an exact name scores highest, then a name or a word of it starting with the query word, then keywords, then a name containing it or a key starting with it, and among equals the shorter name comes first. `at(index)`, `rowOf(index)` and `count` serve the picker's keyboard.

`EmojiUsage` learns the quick reactions (`learned-quick-reactions`): each use adds a point, points fade by half every `kHalfLifeDays`, and Teams' like, heart, laugh, surprised and sad start with a small lasting head start so the row holds still until a habit shows. `quick` is the five with the most points (`kQuick`) that can be picked there, ties by the defaults' order and then the key: an organization's emoji only while `withCustom` is on (otherwise the next takes its place), drawn from its key alone, so it shows before the list is in. The points are in `QSettings`, group `emojiUsage`, written when an emoji is used (`recordUse`; an emoji of the list or an organization's counts, any other key does not); `quickChanged` fires only when the row changed.

## The emoji list

`native/data/emoticons.json` is Teams' own emoticon list (the one its picker reads, published without a sign-in) trimmed to what the picker needs, about 1,650 emoji in nine categories. `native/tools/update-emoticons.py [VERSION]` fetches the list from Teams' static CDN (the script has the address and the default version) and rewrites the file. Reactions must go out with Teams' ids, so the script maps the ids Teams maps to other service keys: `yes` becomes `like` and `star` becomes `starMSER`, and Teams' second thumbs-up (`like`, sent as `likeWithFaceMSER`) is left out, as are duplicates and entries without a Unicode emoji. The file is in the resources, so a build is needed after refreshing it (`protocol-from-known-sources`).

## Known gaps

- A chip's emoji comes from `emojiForKey`, not from the catalog (`EmojiCatalog::emojiFor` has no caller), and that function knows only its named table and keys that start with code points. About 600 of the picker's keys (for example `happyface`, `cwl`, `upsidedownface`) are neither, so a reaction sent or received with one shows as `:happyface:` text.
