---
date: 2026-12-03
summary: Text and pictures from the message box go as one message, the pictures after the text in Teams' pasted-picture form with amsreferences; uploaded on Enter, and the box keeps everything until it is on its way
status: active
---
# Pictures in the same message as the text

The message box sent its text as one message and then each picture as a message of its own, so a picture with a caption arrived as two or more messages. Teams sends text and a pasted picture as one message: the text paragraphs, then each picture in a paragraph of its own, an `<img>` of the media service object with its real width, height and file size, and the objects listed in `amsreferences`. OST measured that form on a Teams client (OST `src/api/messages.rs` `compose_media_html` "pasted", `desktop/src/backend.rs` `send_rich_media`), and OmaTeams now writes it (`PictureMessage`).

- **The pictures go after the text.** OmaTeams' box is plain text with Markdown and the attachments wait above it as chips, so there is no place inside the text for a picture; OST and Teams put one where it was pasted because their box is rich text.
- **Uploaded on Enter, one after the other**, then the message is sent once, as OST does. Teams uploads a pasted picture at once, so its Enter is instant; that can come later if the wait shows.
- **The box keeps everything until the message is on its way**, read-only meanwhile, and keeps it when a file cannot be read or an upload fails, so Enter tries again. OST clears its box first and loses the message when an upload fails. A reply quote taken with the message comes back above the box too.
- **Several pictures, no text:** one message with all of them, no longer one each.
- **Other files** still go through OneDrive or SharePoint as messages of their own, after the text and pictures, although Teams puts them in the same message too: a separate change.
- `itemscope` is the picture's type. The measurement is of a PNG (`png`); other types are written the same way (`jpeg`, `gif`), not measured.
- `blurHash` (the small blurred preview Teams shows while a picture loads, `properties.blurHash`) is not sent: Teams shows the picture without it.

Rejected: keeping a message per picture (not what others see from Teams), and the purple-teams form with a fixed height of 250 the separate picture messages used (not what Teams sends).
