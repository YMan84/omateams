---
date: 2026-12-05
summary: The sidebar's tabs are Chat, Activity, Teams, Calendar, and everything picks a tab by its name (ConversationsPage.tabNames), so Ctrl+1 to Ctrl+4 follow the order drawn and OMATEAMS_START_TAB takes a name
status: active
---
# Activity beside Chat, and tabs by name

**Decision.** The sidebar's tabs are drawn Chat, Activity, Teams, Calendar. Their order is said once, in `ConversationsPage.tabNames` (`chats`, `activity`, `teams`, `calendar`) and the bar's `Tab`s beside it; the views (`chatsView` and the rest), `selectTab`, omawarp's `NumberKeys` (`tabNames: conversations.tabNames`), `OMATEAMS_START_TAB`, the showcase screenshots and the tests pick a tab by its name. `selectTab` and `OMATEAMS_START_TAB` still take a place in the bar too. Ctrl+1 to Ctrl+4 follow the order drawn (omawarp's `decisions/number-keys.md`): Ctrl+2 is Activity, Ctrl+3 Teams, Ctrl+4 Calendar.

**Why.** Activity is the mentions, replies and reactions that lead back into the chats, so it belongs next to Chat rather than after Teams and Calendar. The tabs had been known by their place (0 to 3) in the page, the number keys, the start variable, the showcase script and the tests, so any reorder meant finding every number; by name, a reorder is the two places above.

**Alternatives rejected.** *Ctrl+2 kept on Teams:* the number keys follow the order drawn in every app on omawarp.

**Trade-offs accepted.** Ctrl+2 to Ctrl+4 reach other tabs than before. The page's lists keep their own order inside the `StackLayout`, mapped from the tab's name.
