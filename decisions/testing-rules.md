---
date: 2026-11-30
summary: Every change is tested and the whole suite passes before a commit; a bug fix comes with a test that fails without it; logic goes into pure modules; no real network in tests
status: active
---
# How OmaTeams is tested

- Run the whole suite before saying a change is done; a red test is never weakened, skipped or deleted to make it pass. There is no CI (no remote), so this is the only gate.
- Every bug fix comes with a test that fails without the fix. Where the bug was in QML timing (a row destroyed mid-click, a list resized mid-reset), the test reproduces the condition, for example a stand-in backend that rebuilds the list.
- New logic that does not need the network goes into a pure function or module (like `content.cpp`, `chatparser.cpp`, `emojicatalog.cpp`) with its own `tst_<module>.cpp`, one slot per behavior, named after it.
- Network clients are tested against `FakeServer` (loopback), never the real service; the sign-in tests never touch the system keychain.
- QML is tested in a QML engine with stand-in backends (`tst_composer`, `tst_imageviewer`, `tst_window`); `tst_window` fails on any QML warning, so the window must start clean.
- A change to the interface is checked on screenshots from the test (`OMATEAMS_TEST_SCREENSHOTS`), and the app binary is rebuilt before installing: the tests read QML from the source folder, the app from its compiled resources.

Why: the app is used every day for work, the protocol is undocumented, and a regression found in a real conversation is costly; tests are the record of what each behavior is meant to be.
