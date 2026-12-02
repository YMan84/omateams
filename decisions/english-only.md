---
date: 2026-11-30
summary: Source strings are English and go through qsTr/tr; upstream's 11 translations are kept as they are, untested and not maintained
status: active
---
# English only; translations kept but not maintained

Everything is in English: code, comments, commit messages, documentation and the interface's source strings. User-visible text still goes through `qsTr()` (QML) and `tr()` (C++). The 11 translations upstream made (`native/translations/omateams_<lang>.ts`, compiled in by `lrelease`) are kept as they are but not maintained: new or changed strings are not translated, `update_translations` is not run as part of a change, and a string missing from a language shows in English there. No test checks the translations; the test that did (`tst_translations`) was removed (`c79d75f`).

The Italian left outside the translations (notification event names, an instruction in the old `CLAUDE.md`) was replaced with English (`255d42a`), as were Italian leftovers found later ("e" joining member names, "Generale" for the General channel).

Why: the only user works in English, and keeping 11 languages in step costs every change time for nothing.
