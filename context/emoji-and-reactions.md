# Emoji and reactions

Reactions on messages (parsed from Teams, shown as chips, added and removed with an optimistic update), an organization's own emoji as pictures, the one emoji picker of the window, and the list and the learned quick reactions behind it. Where a message is drawn is `context/messages.md`; where the Activity feed's "reacted" entries come from is `context/presence-and-activity.md`.

## Files

- `native/src/content.cpp`: `emojiForKey` (a reaction key to an emoji) and `customEmojiPicture` (an organization's emoji to its picture URL); `native/src/chatparser.cpp`: `parseReactions`.
- `native/src/backend.cpp`: `toggleReaction`, `reactionPicture`; `native/src/teamsclient.cpp`: `setReaction`.
- `native/qml/MessageBubble.qml`: the reaction chips, the React button, the double click like.
- `native/qml/EmojiPicker.qml`, `native/qml/EmojiCell.qml`; `native/qml/Main.qml`: the one picker (`pickEmoji`, `emojiAnchor`).
- `native/src/emojicatalog.h`, `native/src/emojicatalog.cpp`: `EmojiCatalog`, `EmojiUsage`; `native/data/emoticons.json` and `native/tools/update-emoticons.py`: Teams' emoji list and the script that refreshes it.

## Reactions on a message

Teams keeps reactions as the message property `emotions`: a list of `{key, users: [{mri, time, value}]}`. `ChatParser::parseReactions` turns it into `{key, emoji, count, mine, names}` per reaction, in the order given, skipping one without users; `names` is "You" for ourselves, the person's display name when known and "Someone" otherwise, joined with commas, and `mine` says whether we are among the users. `Content::emojiForKey` gives the emoji: first a table of Teams' named keys (`like`, `heart`, `laugh`, `surprised` and the older Skype names), then keys that start with code points (`1f602_facewithtearsofjoy`, `2764-fe0f_heart`), otherwise `:name:` with anything after a `;` removed. The same function words the Activity feed's "reacted … to your message".

`MessageBubble.qml` draws the reactions as chips hanging over the bubble's bottom edge at its left (`reactions-as-chips`): the emoji, a count when more than one, mine framed in the accent, the names of those who reacted in a tooltip. A click on a chip adds or takes back my reaction (`msg.react`), and the last chip, a React glyph, opens the picker, like the React button among the hover tools. A double click on the bubble or its text likes the message (`like()`: adds `like`, and does nothing when mine is already there).

`Backend::toggleReaction(messageId, key)` finds the message in the open conversation's list or the thread, updates the reactions on screen at once in both models (`MessageModel::setReactions`), and sends `TeamsClient::setReaction`: a `PUT` to `…/messages/<id>/properties?name=emotions` with `{emotions: {key, value: <now ms>}}` to add, a `DELETE` with the key to remove. If the request fails, `reactionFailed` fetches the conversation's newest messages and the real state comes back. A reaction is added with a key Teams' other clients show, which is why the picker's keys are the service's (below). Only reactions in the open conversation can be toggled.

## An organization's own emoji

An organization's emoji has the key `name;documentId` (and `itemtype` `CustomEmoji` in a message's HTML). `Content::customEmojiPicture(gateway, key, animated)` is its picture on the region's media gateway (`TeamsClient::mediaGateway`, learned with the skype token): `{gateway}/v1/objects/{documentId}/views/imgt2`, or `imgt2_anim` for the animated GIF; it is empty for other keys, without a gateway, or for a document id with odd characters. `Backend::reactionPicture(key, animated)` returns the local file from the media cache, or "" while it downloads (`mediaRevision` says when it is there; `context/messages.md`) (`organization-emoji-pictures`).

Inside message text (`parseContent` keeps the emoji at its place between markers) the bubble swaps `:name:` for a picture a little taller than the text, once downloaded and `:name:` until then; text drawn by Qt does not animate, so it shows the first frame. In a reaction chip the picture is an `AnimatedImage` of the animated version that plays only while the window is in front and visible (`Main.qml` `animate`), so an idle or hidden window draws nothing (`no-idle-redraw`). A reaction whose emoji is `:name:` takes the picture path; the others are text.

## The picker

There is one `EmojiPicker` for the window, in `Main.qml`, opened with `app.pickEmoji(anchor, towardStart, callback, beside)`; the callback gets `(key, emoji)`. `Main.qml`'s `emojiAnchor` is the button it is open at, so that message keeps its hover tools while the picker is open. For reactions (`MessageBubble.pickReaction`) it opens beside the button, to its right with its row level with it, so the mouse goes right from React to the emoji, and the pick calls `toggleReaction`. For the message box (`Composer.qml`'s emoji button) it opens above the button, and the pick is inserted at the cursor. When there is no room above for the matches it opens its grid below.

It opens as one compact row (`emoji-picker-teams-list`): the quick reactions (`emojis.quick`) and a narrow "Find" field with the focus. Typing widens it to a grid of the matches, 8 columns and up to 7 rows, shown away from the button while the row stays where it opened; "No emoji found" when there is none. Enter takes the selected emoji (the first at first), Up and Down move a row, Left and Right move one when the cursor is at the end of the text, Esc closes. It is not modal and closes on a press outside. Every pick counts toward the quick reactions (`emojis.recordUse` in `pick`), and a chip clicked to add a reaction counts too.

## The catalog and the quick reactions

`EmojiCatalog` is the context property `emojis` (made in `native/src/main.cpp`). It loads `:/OmaTeams/data/emoticons.json` from the library's resources (`data/data.qrc`) when it is made: a `version` and `categories`, each a title and rows `[key, emoji, name, keywords]`. As a list model it is the picker's grid: rows of up to 8 emoji under a header row per category, or, with a query, only the matches without headers, 240 at most (`kMaxMatches`). A query is split into words and every word must match; an entry scores per word as exact name 6, name starting with it 5, a word of the name starting with it 4, a keyword 3, a keyword starting with it 2, name containing it or key starting with it 1; the best come first, and among equals the shorter name. `at(index)`, `rowOf(index)` and `count` serve the picker's keyboard.

`EmojiUsage` learns the quick reactions (`learned-quick-reactions`): each use adds a point, points fade by half every 30 days (`kHalfLifeDays`), and Teams' like, heart, laugh and surprised start with a small lasting head start (2.0, less 0.1 per place) so the row holds still until a habit shows. `quick` is the four with the most points (`kQuick`), ties by the defaults' order and then the key. The points are in `QSettings`, group `emojiUsage`, one key per emoji as `points;ms`, written when an emoji is used (`recordUse`; an emoji that is not in the list, such as an organization's, does not count); `quickChanged` fires only when the row changed.

## The emoji list

`native/data/emoticons.json` is Teams' own emoticon list (the one its picker reads, published without a sign-in) trimmed to what the picker needs, about 1,650 emoji in nine categories. `native/tools/update-emoticons.py [VERSION]` fetches `…/personal-expressions/v1/metadata/<version>/en-us.json` from Teams' static CDN (the script has the default version) and rewrites the file. Reactions must go out with Teams' ids, so the script maps the ids Teams maps to other service keys: `yes` becomes `like` and `star` becomes `starMSER`, and Teams' second thumbs-up (`like`, sent as `likeWithFaceMSER`) is left out, as are duplicates and entries without a Unicode emoji; keywords are lowercased and sorted. The file is in the resources, so a build is needed after refreshing it (`protocol-from-known-sources`).

## Known gaps

- A chip's emoji comes from `emojiForKey`, not from the catalog (`EmojiCatalog::emojiFor` has no caller), and that function knows only its named table and keys that start with code points. About 600 of the picker's keys (for example `happyface`, `cwl`, `upsidedownface`) are neither, so a reaction sent or received with one shows as `:happyface:` text.
