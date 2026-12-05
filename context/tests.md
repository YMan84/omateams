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

Building and running the suite is in `build-instructions.md`; the tests are built by default (`include(CTest)` makes `BUILD_TESTING` on). The rules for testing a change, and why there is no CI, are in the decision `testing-rules`.

`omateams_test` (`native/tests/CMakeLists.txt`) links each executable with `omateams_core`, the static library of everything but `main.cpp`, so the tests run the app's own code, and defines `OMATEAMS_QML_DIR` (the source `native/qml/` folder) and `OMATEAMS_TEST_DATA_DIR`. It also sets `QT_QPA_PLATFORM=offscreen` on every test ctest runs, so no display is needed and nothing appears on the desktop; a test binary run directly needs it on the command line. `tst_imageviewer_2x` is a second ctest entry running the `tst_imageviewer` binary at `QT_SCALE_FACTOR=2`, because the viewer must count a picture pixel as a screen pixel on a HiDPI screen. `qml_syntax` runs `qmllint` over every `native/qml/*.qml` (when `qmllint` is found): syntax errors fail it and its many warnings about the `backend` context object are tolerated. `tst_callengine` is registered like the others but skips itself unless `OMATEAMS_TEST_ENGINE=1` (it opens the microphone, needs webrtcbin and a PulseAudio or PipeWire server): `OMATEAMS_TEST_ENGINE=1 ctest --test-dir native/build -R tst_callengine --output-on-failure`.

## Faking the outside world

Network clients are tested against `FakeServer`: it records each request and answers with what the test set, a fixed status and body or a `respond` function. A client gets injection points for it, and a new service client gets the same: `TeamsClient::setTokens` (the chat service token) and `setHosts` (the other Microsoft hosts), `OAuth::setAuthority` and `setTokenStore` (an in-memory store, so no test touches the system keychain), `FileUploader::setGraphBase`. Code that touches the disk takes a path: `Theme(folder)` reads a temporary theme folder and asks nothing of the shell or Hyprland, `Preferences(file)` an ini file; the cache and settings tests set `XDG_CACHE_HOME` or `XDG_CONFIG_HOME` to a temporary folder before anything reads them; `tst_demo` sets `OMATEAMS_DEMO` before the first `Demo::enabled()` call, which caches it. `callengine` (GStreamer) and the HTTP part of `nativecall` are covered only through the pure modules they use (`calljson`, `trouterframes`, `sdpdialect`), the opt-in `tst_callengine` and `omateams-offer-test`.

## QML tests

`tst_composer`, `tst_imageviewer` and `tst_settingspage` load one component in a `QQmlEngine` with a small C++ `BackendStub` object, `Theme` and `Preferences` on the context, and the Basic style; the stub records what the component asks of it. `tst_composer` can save a render of the message box with `OMATEAMS_TEST_SCREENSHOT=<file.png>`.

`tst_window` loads the real `native/qml/Main.qml` with `native/tests/data/FakeBackend.qml` as `backend`: a `QtObject` with every property, signal and method the window uses, whose list models are the app's real ones, filled from C++ with made-up people, and a `calls` list that records what the window asked. Its `selectChat` helper sets the chat's rows again after selecting it, as `Backend` loads them afresh (which puts the view at the newest): the made-up rows are set before the list is first shown, when it can only guess their heights, and tests that hover or measure the newest message passed or failed on that guess. A new `backend.` use in QML needs the matching property or function in `FakeBackend.qml`, or the window warns. It loads the window through omawarp's `TestWindow` (`omawarptest.h`), which sets the Basic style and collects the engine's warnings, then sizes it as the compositor would and waits for the interface to show (`Main.qml`'s `awaitSize`). The window is driven by name (`item("chatList")`, `shown("statusBar")`, `call("openChat")` and so on), so a component a test needs gets an `objectName`; `item()` and `shown()` are `TestWindow`'s, where a missing item fails the test and gives a stand-in instead of a crash, and `call()` is the test's own, which fails the test when the window has no such function. Three things it enforces for the whole window (`context/window.md`):

- Every step must leave the QML log clean: the engine's `warnings` signal collects into a list and `cleanup()` fails the slot if it is not empty. A binding loop, an undefined property or a missing `required` property fails the suite.
- `everyQmlFileIsInTheAppsResources`: the tests load QML from the source folder and the app from `native/qml/qml.qrc`, so every `*.qml`, `*.js` or `*.png` in `native/qml/` must have a `<file>` line there.
- `anIdleWindowDrawsNothing`: after the chat settles, with the text cursor, animated emoji and downloads out of the way, `frameSwapped` is counted for 1.5 s and must be zero (`no-idle-redraw`).

It also checks the layout (three columns, one on a narrow window), the dialogs, the Activity tab, the presence rings, Ctrl+F, the emoji picker, the call bar and a recolor on a theme switch. With `OMATEAMS_TEST_SCREENSHOTS=<folder>` it saves pictures of the window on a dark and a light theme to look at. The offscreen platform draws with Qt Quick's software backend, which leaves out shader effects (`MultiEffect`: the jumped-to message's glow, avatar pictures cut round); for pictures with them, add `QSG_RHI_BACKEND=opengl QT_QUICK_BACKEND=rhi`, which draws offscreen on the GPU.

## moc and raw strings

moc misreads two things inside a raw string literal in a test file and then silently drops the whole test class, and the executable fails to link on its vtable: a `\"` inside the raw string, and a `//` inside it (taken for a comment, so the rest of the line, braces included, disappears). Build such JSON with `QJsonObject`, or keep the raw string alone on its line.

## Coverage

`cmake -S native -B native/build-coverage -DBUILD_TESTING=ON -DOMATEAMS_COVERAGE=ON`, then `cmake --build native/build-coverage --target coverage`: a separate build folder, because `OMATEAMS_COVERAGE` adds `--coverage -O0 -g` to `omateams_core`. The target runs ctest, then `gcovr` (found on the path, or `-DGCOVR_EXECUTABLE=<path>`; `pacman -S gcovr`) over `native/src/`, and writes `coverage/index.html`, `summary.txt` and `coverage.xml` under that folder. Its `DEPENDS` list names the test executables it builds first.

## Known gaps

- The coverage target's `DEPENDS` list lacks `tst_theme`, `tst_connection`, `tst_preferences`, `tst_messagestore`, `tst_historycrawler`, `tst_emojicatalog`, `tst_markdownhighlighter`, `tst_window`, `tst_desktopintegration`, `tst_signinhelper`, `tst_chatrows`, `tst_startrequest` and `tst_notifier`, so a coverage build folder that was not built in full cannot run them.
