---
date: 2026-12-01
summary: A page of messages is ordered by when each message was written (then id), as the database orders them; the service orders a page by last change
status: active
---
# Messages in the order they were written

The chat service returns a page ordered by each message's last change, so a message deleted or edited after a newer one was sent comes after it. The database orders by when each was written (time, then id). At start-up the saved copy showed and then the live page replaced it, and the two swapped places. `parseMessages` now sorts each page newest first by the time the message was written, ties by id, exactly as `MessageStore` orders them, so the database and live pages always agree and nothing moves (`cache-what-the-list-shows`). Teams itself shows messages in written order.
