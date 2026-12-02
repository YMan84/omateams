---
date: 2026-11-30
summary: Message search is SQLite FTS5 with the trigram tokenizer, so words match inside words (deploy finds redeployed); short words fall back to LIKE
status: active
---
# Search with FTS5 trigrams

Search runs over everything in the database (`sqlite-message-store`) through an FTS5 index with the trigram tokenizer (`messages_fts`, kept in step with `messages` by triggers), as `ccs` does for Claude Code conversations: a word matches inside other words, so "deploy" finds "redeployed". Words of three letters or more go through the index; shorter ones (which trigrams cannot match) are matched with LIKE, escaped. Deleted messages are never found.

The cost: the index is about three times the size of the text. For a few hundred thousand messages that is tens of MB, which is fine on disk.

Rejected: whole-word search (an index about half the text, but "deploy" would not find "redeployed").
