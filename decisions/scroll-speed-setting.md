---
date: 2026-11-30
summary: Every list scrolls through WheelScroll (from Omabraid): touchpad pixels or wheel lines times a speed, ×4 by default and set in Settings, with no momentum
status: active
---
# Scroll as fast as the rest of the desktop

Qt Quick passes a touchpad's movement on one to one, as the compositor scaled it; GTK apps and browsers multiply it by their own factor, so Qt Quick lists felt several times slower than the rest of the desktop. Every list scrolls through `WheelScroll.qml` (from Omabraid): the touchpad's pixels, or the wheel's lines, times `preferences.scrollSpeed`, which is 4 to start and chosen in Settings (kept between 0.5 and 20). There is no momentum: a list stops when the fingers stop.

## Amended 2026-12-05

The multiplier is now a fine-tune around 1 on top of the browsers' convention, which omawarp's `WheelScroll` applies (its `decisions/touchpad-scrolling.md`: a touchpad's movement times 12 on Wayland, as Chromium and so Electron apps do, momentum after the fingers lift, a wheel notch as its lines). Settings offers × 0.5 to × 3, × 1 scrolling as the browsers do; it is kept as `scrollFactor`, and the old `scrollSpeed` (4 or 5, a raw multiple of what Qt passed on) is not read.

## Amended again 2026-12-05

The speed is omawarp's `Scrolling` alone, which keeps it (`scrollFactor` in `~/.config/omateams/settings.ini`): omawarp's `CommandPalette` offers Scroll faster and Scroll slower in every app, and a copy in OmaTeams' preferences, pushed one way into `Scrolling`, would have undone them at the next start. `Preferences::scrollSpeed` and `followScrollSpeed` are gone; the Settings list reads and sets `Scrolling.speed`, showing a speed the palette set between its presets as itself.
