# OmaTeams

OmaTeams is the operator's native Microsoft Teams client for Omarchy (Arch Linux with Hyprland), for a work account: C++ and plain Qt 6 Quick, drawn in the live Omarchy theme, talking to the Teams services directly with no browser engine in the app. 

Paths in these docs are relative to the repository root, `~/Git/omateams`; `cd` there before running anything.

## Docs

- `CLAUDE.local.md` (gitignored; absent on a fresh clone): this machine's own rules, how to build and install here and how the operator's running app is handled. When it is there, it comes before the generic commands below. Its longer notes are in `local/`, gitignored too.
- `plan.md`: goals, open questions, non-goals, architecture anchors and the roadmap. Read it when asked what is left.
- `decisions/`: what has been decided and why, one file per decision named by its slug. `decisions/CLAUDE.md` has the rules and a command that lists every decision with its summary.
- `discussions/`: longer reasoning that spans decisions (the Qt Quick rewrite, nothing moving at start-up).
- `build-instructions.md`: packages, building, testing, installing, a sandboxed second instance.
- OST (`https://github.com/RandyNorthrup/ost`), another Teams client (Rust and Qt), is the main reference for what Teams sends and expects. Before implementing a Teams feature or fixing a bug in one, look at how OST does it: `docs/spec/` (protocol and interface notes measured on Teams, one file per area), `src/api/` (requests and message formats), `desktop/src/backend.rs` and `desktop/qml/` (how its client uses them). Cite it in a comment (`protocol-from-known-sources`); never build, run or fix OST itself. Where its clone is on this machine: `CLAUDE.local.md`.
- `README.md`: for people using the app. `packaging/README.md`: installing the package on another machine. `native/tests/README.md`: what each test file covers. `native/docs/calling-protocol.md`: the Teams calling protocol as understood.
- `context/`: how each part works today. Read the matching file before touching a part:

| File | Covers |
|---|---|
| `context/architecture.md` | Start here: the files, how the pieces fit, where data lives, environment variables |
| `context/sign-in.md` | The sign-in helper, tokens and the keychain, silent renewal, sign-out |
| `context/connection.md` | TeamsClient and its hosts, errors, the Trouter push channel, sync, the connection status |
| `context/desktop-integration.md` | One window per user and the requests it takes (`--open-chat`, the cards' buttons), the launcher's chats file, tray, notifications and their sound |
| `context/conversations.md` | The chat list, channels, chats we cannot use, the saved chat list, the list's search |
| `context/messages.md` | Parsing and drawing messages, quotes, code, pictures and the viewer, the message box and Markdown |
| `context/message-store.md` | The SQLite database, Keep full history, Ctrl+F, jumping to a message |
| `context/emoji-and-reactions.md` | Reactions, organization emoji, the emoji picker and Teams' list, learned quick reactions |
| `context/window.md` | `Main.qml`'s layout, the theme, the components, the keys and the key list, scrolling, idle drawing, dialogs |
| `context/presence-and-activity.md` | Presence and rings, the status menu, the Activity feed, the calendar, notifications |
| `context/calls.md` | Native calls, screen sharing, the call bar, `omateams-offer-test` |
| `context/tests.md` | The test suite, FakeServer, QML tests, coverage |
| `context/showcase.md` | Showcase mode: the app on a made-up company for screenshots and promo material |

## Folders

- `native/`: the CMake project: `omawarp/` (a git submodule: omawarp, the operator's apps' shared base, whose theme and components the window is drawn with; read its `AGENTS.md`, never edit this copy: change `~/Git/omawarp-framework`, commit there, then `git submodule update --remote native/omawarp`), `src/` (C++; all but `main.cpp` is the library `omateams_core`), `qml/` (the interface, listed in `qml/qml.qrc`), `tests/`, `signin/` (the `omateams-signin` helper), `call/` (developer-only protocol recorder), `data/`, `tools/`, `translations/` (upstream's, not maintained), `docs/`.
- `showcase/`: the made-up company of showcase mode, and the scripts that make `docs/screenshots/` and the banners (`showcase/README.md`).
- `packaging/arch/`: the PKGBUILD. `LICENSES/`: notices for code copied in (omaci's theme, MIT, now in omawarp). `docs/`: screenshots and branding for the README.

## Checking a change

```bash
cmake --build native/build
QT_QPA_PLATFORM=offscreen ctest --test-dir native/build -j2 --output-on-failure
cmake --install native/build   # only after building the app itself
```

An interface change is also looked at: `OMATEAMS_TEST_SCREENSHOTS=<folder> QT_QPA_PLATFORM=offscreen native/build/tests/tst_window`.

## Working rules

- Keep `context/` current in the same change as the behavior it describes; a new decision is a new file in `decisions/`; `plan.md` is the contract.
- Ask the operator before an architectural choice or a new dependency; discuss a feature's approach before building it.
- Every change is tested; a bug fix comes with a test that fails without it; a red test is never weakened (`testing-rules`).
- Never invent a Teams endpoint or field; cite purple-teams, a capture or OST, and log unknown shapes first (`protocol-from-known-sources`).
- Source strings in English through `qsTr()`/`tr()`; never translate or run `update_translations` (`english-only`). American spelling.
- Nothing in QML has a fixed color or size: take it from `theme` (`live-omarchy-theme`).
- Git: a branch per change off `main`, commit once the suite passes, fast-forward merge, delete the branch, never push; whole files, no AI-attribution trailer, messages never hard-wrapped (`branch-per-change`).

## Security invariants — never regress these

1. No token, cookie or TURN credential in logs, captures or test output; mask them. (`web-signin-helper`)
2. The Skype token goes only to Microsoft's media hosts, and their redirects are never followed with it (`MediaCache::isProtectedImage`).
3. A test or second instance never reaches the operator's keychain: own XDG folders, an empty runtime folder, no D-Bus, another user name (`build-instructions.md`); tests use FakeServer and an in-memory token store, never the network (`testing-rules`).
4. The message database is readable only by the user (folder 700, file 600), and it and the saved state are deleted on sign-out (`sqlite-message-store`).
5. A downloaded file's name never escapes the folder it is saved to; picture downloads are capped at 15 MB.
6. Links sent out carry `rel="noreferrer noopener"`; received HTML is drawn as Qt rich text, never in a browser engine (`markdown-message-box`).

## Gotchas

- The tests read QML from `native/qml/`; the app runs the copy compiled into it. Build the app before `cmake --install`, or the old interface gets installed.
- Every QML, JS and PNG file must be listed in `native/qml/qml.qrc` (`tst_window` checks), and the window must start without a QML warning.
- A binding that calls a theme function (`theme.mix()`, `theme.person()`) must also read `theme.colors`, or it does not follow a theme switch.
- A handler running inside a list row must not rebuild that list's model: the row is destroyed mid-handler. Update rows in place.
- In a test file, a `\"` or `//` inside a raw string literal makes moc drop the whole test class (a vtable link error); build JSON with `QJsonObject`.
- After a Qt upgrade, run `cmake native -B native/build` again before building.
