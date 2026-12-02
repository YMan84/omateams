---
date: 2026-12-02
summary: A channel's @mention list is its team's roster from the chat service (first 100 members), fetched when one of its channels is first opened in a session
status: active
---
# A channel's @mentions come from its team's roster

The @mention popup lists the people of the open conversation. Chats have their members from the chats-and-teams summary, but channels had none, so typing "@" in a channel showed nothing. A channel now lists its team's roster: `GET {chatsvc}/v1/threads/{team thread}/members?view=msnp24Equivalent&pageSize=100`, the call OST makes (`team_member_mris` in its `src/api/channels.rs`). It goes to the chat service with the token already in use, so no new host or sign-in. It is asked for once per team per session, when one of the team's channels is first opened, and names not known yet come from the existing profile lookup.

Accepted limits: only the first page of 100 members (the response's other keys are logged to see whether the service says there are more); a private channel offers the whole team, including people who cannot see it; no @channel, @team or tag mentions, which are not used.

Rejected: Teams' own mention search (`SearchMentionsV3`, Substrate), which searches users, tags, channels and apps as you type. It finds more, but it is another service and request shape not yet captured, for results the roster already covers.
