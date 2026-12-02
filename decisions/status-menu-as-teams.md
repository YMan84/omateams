---
date: 2026-11-30
summary: The status menu ticks only the actual status, offers Appear offline as Teams does, and shows a chosen status at once before the service confirms it
status: active
---
# The status menu behaves as Teams'

The status menu ticks the status the service reports, never the last click (Qt's checkable menu entries tick themselves and stopped following the state, so several statuses stayed ticked; `MenuEntry` has a `marked` property bound to the state instead). "Appear offline" works as in Teams. A chosen status shows at once, as Teams does, and is read back from the service once taken, which also restores the real one if the service refused it. Each change is logged.
