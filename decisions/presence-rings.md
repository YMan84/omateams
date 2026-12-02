---
date: 2026-12-01
summary: Availability is a thin ring around every avatar in its color, not a dot in the corner; the picture is inset so every avatar keeps the same size
status: active
---
# Availability as a ring around the avatar

The corner dot was small on the 34 px sidebar avatars (about 6 px of color); making it bigger covered more of the face. Availability is now a ring around the picture in the availability's color (green available, yellow away, red busy and do not disturb, gray offline), on every avatar: the sidebar, messages, the person card and the dialogs' people lists. The ring is 5.6% of the avatar's width (at least 1.5 px), first tried at 7.5% and thinned by a quarter, with a small gap between ring and picture. The picture is inset by the ring and gap even with no availability to show (groups, channels), so every avatar in a list is the same size. `PresenceAvatar` keeps the dot as `presenceStyle: "dot"`.

Rejected: a bigger corner dot (45% of the avatar, hanging past its edge): easier to see, but it covered the face, and color around the whole picture reads at a glance.

## Amended 2026-12-02

Availability can also be Teams' dot in the corner, chosen in Settings; the ring stays the default (`avatar-settings`).

The dot is now the default, as in Teams; the ring is the choice in Settings (`avatar-settings`).
