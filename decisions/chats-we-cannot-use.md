---
date: 2026-11-30
summary: A chat the service no longer lets us read is marked read for good, learned at start-up without opening it, and can be hidden on this computer
status: active
---
# Chats we are no longer in

Teams keeps chats in the list after the user has left or been removed, and the service answers 403 (AclCheckFailed) to every read of them. Such a chat would be unread forever and would raise an error each time it is opened. OmaTeams learns at start-up which chats these are by probing their read markers (`ChatExclusions`, `native/src/chatexclusions.*`), marks them read for good, shows "You are no longer a member of this chat." when one is opened, and offers to hide it on this computer.

Some chats also refuse the service's own "hidden" property (400 "not allowed"); those are hidden locally instead. The exclusions are saved with the chat list.

Rejected: removing such chats from the list automatically (a chat could be re-joined, and its history is still worth reading), and reporting the 403 as an error (it is the normal state of such a chat).
