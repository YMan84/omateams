---
date: 2026-12-01
summary: Why the window rearranged itself a second or two after start-up, and the rule that came out of it
---
# Nothing moves at start-up

The decisions are `start-from-cache`, `cache-what-the-list-shows`, `connection-status-overlay`, `messages-in-written-order` and `channel-post-order-by-activity`. This is how the causes were found and the rule that ties them together.

## The mechanism

At start-up the window shows saved data at once, then the live data replaces it about one and a half seconds later, when the connection is up. Anything that differs between the two copies jumps at that moment. Screen recordings of a start, cut into frames four a second and compared frame to frame (`ffmpeg`, `magick compare`), showed exactly when something changed and what.

## What differed

- The chat list: the saved list did not keep pinned (or muted), so only the channels shown among chats looked pinned until the live list moved the real pins to the top.
- A channel's posts: the database ordered them by their own time, the live page by the service's order. Teams' window orders by activity (a post with a new reply moves down), and the service's order also counts reactions and edits, so neither matched; both now use activity.
- A chat's messages: the service orders a page by each message's last change, so a message deleted after a newer one was sent came after it. Both copies now use written order.
- The connection status: a row under the columns, so everything shifted when it appeared and again when it went. It now floats over a corner.
- Presence: not saved, so the rings and the own status appeared a few seconds late. The last known presence is now saved.

## The rule

What the start-up window shows comes from the saved copy, and the saved copy must hold everything that copy shows, in the order the live data will have it. A new thing on screen at start-up either gets saved too, or appears in a place where its arrival moves nothing.

One stale case remains by design: a saved availability can be wrong for the few seconds until the live presence arrives.
