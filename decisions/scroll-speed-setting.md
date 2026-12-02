---
date: 2026-11-30
summary: Every list scrolls through WheelScroll (from Omabraid): touchpad pixels or wheel lines times a speed, ×4 by default and set in Settings, with no momentum
status: active
---
# Scroll as fast as the rest of the desktop

Qt Quick passes a touchpad's movement on one to one, as the compositor scaled it; GTK apps and browsers multiply it by their own factor, so Qt Quick lists felt several times slower than the rest of the desktop. Every list scrolls through `WheelScroll.qml` (from Omabraid): the touchpad's pixels, or the wheel's lines, times `preferences.scrollSpeed`, which is 4 to start and chosen in Settings (kept between 0.5 and 20). There is no momentum: a list stops when the fingers stop.
