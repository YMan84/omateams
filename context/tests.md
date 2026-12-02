# Tests

The regression suite: one Qt Test executable per module in `native/tests/`, run by ctest, offscreen, against fakes (`testing-rules`). Nothing talks to the real network, the keychain or the user's settings, and the whole window is loaded in a test that fails on any QML warning. This file is how the suite is arranged and its traps; what each file covers is the table in `native/tests/README.md`.

## Files

- `native/tests/CMakeLists.txt`: `omateams_test(name)` registers each `tst_<module>.cpp`; the extra ctest entries (`tst_imageviewer_2x`, `qml_syntax`) and the coverage target are here and in `native/CMakeLists.txt`.
- `native/tests/README.md`: the per-file table of what is covered, and how to run and write a test.
- `native/tests/fakeserver.h`: `FakeServer`, an HTTP server on loopback that records requests and answers as configured.
- `native/tests/data/`: `FakeBackend.qml` (the window's stand-in backend), `emoji.gif`, and the recorded SDPs `tst_callengine` uses.
- `native/tests/tst_window.cpp`, `tst_composer.cpp`, `tst_imageviewer.cpp`, `tst_settingspage.cpp`: the QML tests.
- `native/tests/offer_dump.cpp`: `omateams-offer-test`, a developer tool and not a test (`context/calls.md`).

## Running

The tests are built by default (`include(CTest)` makes `BUILD_TESTING` on):

    cmake -S native -B native/build && cmake --build native/build
    ctest --test-dir native/build --output-on-failure

`omateams_test` links each executable with `omateams_core`, the static library of everything but `main.cpp`, so the tests run the app's own code, and defines `OMATEAMS_QML_DIR` (the source `qml/` folder) and `OMATEAMS_TEST_DATA_DIR`. Every test runs with `QT_QPA_PLATFORM=offscreen`, so no display is needed and nothing appears on the desktop. `tst_imageviewer_2x` is a second ctest entry running the `tst_imageviewer` binary at `QT_SCALE_FACTOR=2`, because the viewer must count a picture pixel as a screen pixel on a HiDPI screen. `qml_syntax` runs `qmllint` over every `qml/*.qml` (when `qmllint` is found): syntax errors fail it and its many warnings about the `backend` context object are tolerated. `tst_callengine` is registered like the others but skips itself unless `OMATEAMS_TEST_ENGINE=1` (it opens the microphone, needs webrtcbin and a PulseAudio or PipeWire server): `OMATEAMS_TEST_ENGINE=1 ctest --test-dir native/build -R tst_callengine --output-on-failure`.

Rules that go with it: the suite runs before a change is called done; a red test is never weakened, skipped or deleted to get it green; every bug fix comes with a test that fails without the fix; new logic that needs no network goes into a pure function or module with its own `tst_<module>.cpp`, one slot per behavior, named after it. There is no CI: this fork has no remote of its own (`origin` is upstream and nothing is pushed), so the suite is run by hand before committing.

## Faking the outside world

Network clients are tested against `FakeServer` (`start()`, `base()`, `waitForRequests`, `reset()`; each `Request` has method, path, query, headers and body, and `status`, `answer`, `extraHeaders` or a `respond` function set the reply). A client gets injection points for it, and a new service client gets the same: `TeamsClient::setTokens` (the chat service token) and `setHosts` (the other Microsoft hosts), `OAuth::setAuthority` and `setTokenStore` (an in-memory store, so no test touches the system keychain), `FileUploader::setGraphBase`. Code that touches the disk takes a path: `Theme(folder)` reads a temporary theme folder and asks nothing of the shell or Hyprland, `Preferences(file)` an ini file; the cache and settings tests set `XDG_CACHE_HOME` or `XDG_CONFIG_HOME` to a temporary folder before anything reads them; `tst_demo` sets `OMATEAMS_DEMO` before the first `Demo::enabled()` call, which caches it. `callengine` (GStreamer) and the HTTP part of `nativecall` are covered only through the pure modules they use (`calljson`, `trouterframes`, `sdpdialect`), the opt-in `tst_callengine` and `omateams-offer-test`.

## QML tests

`tst_composer`, `tst_imageviewer` and `tst_settingspage` load one component in a `QQmlEngine` with a small C++ `BackendStub` object, `Theme` and `Preferences` on the context, and the Basic style; the stub records what the component asks of it. `tst_composer` can save a render of the message box with `OMATEAMS_TEST_SCREENSHOT=<file.png>`.

`tst_window` loads the real `qml/Main.qml` with `data/FakeBackend.qml` as `backend`: a `QtObject` with every property, signal and method the window uses, whose list models are the app's real `ConversationModel`, `MessageModel`, `ActivityModel` and the others, filled from C++ with made-up people, and a `calls` list that records what the window asked. A new `backend.` use in QML needs the matching property or function in `FakeBackend.qml`, or the window warns. The window is resized to 1300x820 and driven by name: `item("chatList")`, `shown("statusBar")`, `call("openChat")` and so on, so a component a test needs gets an `objectName`. Three things it enforces for the whole window (`context/window.md`):

- Every step must leave the QML log clean: the engine's `warnings` signal collects into a list and `cleanup()` fails the slot if it is not empty. A binding loop, an undefined property or a missing `required` property fails the suite.
- `everyQmlFileIsInTheAppsResources`: the tests load QML from the source folder and the app from `qml/qml.qrc`, so every `*.qml`, `*.js` or `*.png` in `qml/` must have a `<file>` line there.
- `anIdleWindowDrawsNothing`: after the chat settles, with the text cursor, animated emoji and downloads out of the way, `frameSwapped` is counted for 1.5 s and must be zero (`no-idle-redraw`).

It also checks the layout (three columns, one on a narrow window), the dialogs, the Activity tab, the presence rings, Ctrl+F, the emoji picker, the call bar and a recolor on a theme switch. With `OMATEAMS_TEST_SCREENSHOTS=<folder>` it saves pictures of the window on a dark and a light theme to look at.

## moc and raw strings

moc misreads two things inside a raw string literal in a test file and then silently drops the whole test class, and the executable fails to link on its vtable: a `\"` inside the raw string, and a `//` inside it (taken for a comment, so the rest of the line, braces included, disappears). Build such JSON with `QJsonObject`, or keep the raw string alone on its line. A link error about a missing vtable for a test class usually means this.

## Coverage

`cmake -S native -B native/build-coverage -DBUILD_TESTING=ON -DOMATEAMS_COVERAGE=ON`, then `cmake --build native/build-coverage --target coverage`: a separate build folder, because `OMATEAMS_COVERAGE` adds `--coverage -O0 -g` to `omateams_core`. The target runs ctest, then `gcovr` (found on the path, or `-DGCOVR_EXECUTABLE=<path>`; `pacman -S gcovr`) over `src/`, and writes `coverage/index.html`, `summary.txt` and `coverage.xml` under that folder. Its `DEPENDS` list names the test executables it builds first.

## Known gaps

- The per-file table in `native/tests/README.md` does not list `tst_chatexclusions`, `tst_chatrows`, `tst_instance` and `tst_websignin`.
- The coverage target's `DEPENDS` list lacks `tst_theme`, `tst_connection`, `tst_preferences`, `tst_messagestore`, `tst_historycrawler`, `tst_emojicatalog`, `tst_markdownhighlighter`, `tst_window`, `tst_desktopintegration`, `tst_signinhelper`, `tst_chatrows` and `tst_instance`, so a coverage build folder that was not built in full cannot run them.
