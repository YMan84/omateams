cmake_minimum_required(VERSION 3.20)
project(omateams VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

# The client itself has no browser engine. The sign-in is the OAuth device code flow, or, where the
# tenant blocks that, Teams on the web's browser sign-in in the small omateams-signin helper below.
find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets Qml Quick QuickControls2 Network WebSockets DBus Multimedia Sql LinguistTools)
# Native calls: WebRTC through GStreamer (video frames go to Qt Multimedia's QVideoSink).
find_package(PkgConfig REQUIRED)
pkg_check_modules(GST REQUIRED IMPORTED_TARGET gstreamer-1.0 gstreamer-webrtc-1.0 gstreamer-sdp-1.0 gstreamer-video-1.0 gstreamer-app-1.0)
# Tray icon.
find_package(KF6StatusNotifierItem REQUIRED)
# Trouter bodies can be gzip-compressed.
find_package(ZLIB REQUIRED)
# Refresh token storage in KWallet / Secret Service.
find_package(Qt6Keychain REQUIRED)
# Desktop notifications for new messages.
find_package(KF6Notifications REQUIRED)
# Idle detection for the "Away" presence: keyboard and mouse input on the whole desktop.
find_package(KF6IdleTime REQUIRED)

# omawarp (native/omawarp, a git submodule): the operator's apps' shared base, whose theme and
# components the window is drawn with (omawarp's decisions/desktop-look.md). Its QML module sits beside
# the app's in the build folder.
set(QT_QML_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml)
add_subdirectory(omawarp)

# Everything but main() is a static library, so the tests link the same code as the app.
add_library(omateams_core STATIC
    src/backend.cpp
    src/backend.h
    src/agentlauncher.cpp
    src/agentlauncher.h
    src/chatreader.cpp
    src/chatreader.h
    src/avatarcache.cpp
    src/avatarcache.h
    src/chatparser.cpp
    src/chatparser.h
    src/chatrows.cpp
    src/chatrows.h
    src/instance.cpp
    src/instance.h
    src/connection.cpp
    src/connection.h
    src/content.cpp
    src/content.h
    src/emojicatalog.cpp
    src/emojicatalog.h
    # Teams' emoji list for the picker (refreshed by tools/update-emoticons.py).
    data/data.qrc
    src/markdownhighlighter.cpp
    src/markdownhighlighter.h
    src/mediacache.cpp
    src/mediacache.h
    src/mediadevices.cpp
    src/mediadevices.h
    src/historycrawler.cpp
    src/historycrawler.h
    src/messagestore.cpp
    src/messagestore.h
    src/trouter.cpp
    src/trouter.h
    src/trouterframes.cpp
    src/trouterframes.h
    src/fileuploader.cpp
    src/fileuploader.h
    src/desktopintegration.cpp
    src/desktopintegration.h
    src/screencast.cpp
    src/screencast.h
    src/sdpdialect.cpp
    src/sdpdialect.h
    src/demo.h
    src/callengine.cpp
    src/callengine.h
    src/calljson.cpp
    src/calljson.h
    src/nativecall.cpp
    src/nativecall.h
    src/chatexclusions.cpp
    src/chatexclusions.h
    src/oauth.cpp
    src/oauth.h
    src/websignin.cpp
    src/websignin.h
    src/signinhelper.cpp
    src/signinhelper.h
    src/presenceinfo.cpp
    src/presenceinfo.h
    src/showcase.cpp
    src/showcase.h
    src/statecache.cpp
    src/statecache.h
    src/teamsclient.cpp
    src/teamsclient.h
    src/picturemessage.cpp
    src/picturemessage.h
    src/models.cpp
    src/models.h
    src/preferences.cpp
    src/preferences.h
    src/theme.cpp
    src/theme.h
)
target_include_directories(omateams_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(omateams_core PUBLIC
    omawarp omawarpplugin
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Network Qt6::WebSockets Qt6::Multimedia Qt6::Sql
    ZLIB::ZLIB
    Qt6Keychain::Qt6Keychain
    KF6::Notifications
    KF6::IdleTime
    KF6::StatusNotifierItem
    PkgConfig::GST
    Qt6::DBus
)

add_executable(omateams
    src/main.cpp
    qml/qml.qrc
)

# Source strings are English; translations/*.ts hold the other languages (Qt Linguist),
# compiled and embedded at build time, picked by the system locale at start-up.
# Refresh the .ts files after changing strings: cmake --build native/build --target update_translations
# (the QML files are listed explicitly: lupdate does not look inside the .qrc)
file(GLOB OMATEAMS_QML_SOURCES CONFIGURE_DEPENDS qml/*.qml)
qt_add_translations(omateams
    SOURCE_TARGETS omateams omateams_core
    SOURCES ${OMATEAMS_QML_SOURCES}
    TS_FILES
        translations/omateams_it.ts
        translations/omateams_de.ts
        translations/omateams_fr.ts
        translations/omateams_es.ts
        translations/omateams_pt_BR.ts
        translations/omateams_zh_CN.ts
        translations/omateams_ja.ts
        translations/omateams_ru.ts
        translations/omateams_ko.ts
        translations/omateams_nl.ts
        translations/omateams_pl.ts
    RESOURCE_PREFIX "/i18n")

target_link_libraries(omateams PRIVATE omateams_core)

# omateams-read: the kept conversations printed for agents, read-only (read/main.cpp). It links the
# library for MessageStore and ChatReader; --as-needed drops the GUI libraries it never calls, so it
# starts fast.
add_executable(omateams-read read/main.cpp)
target_link_libraries(omateams-read PRIVATE omateams_core)
target_link_options(omateams-read PRIVATE LINKER:--as-needed)

# The sign-in helper: Microsoft's sign-in page in a small QtWebEngine window, only to catch the answer
# (see signin/main.cpp). It runs for a few seconds at sign-in, and silently every few hours to renew the
# 24-hour browser sign-in; the app itself never loads a browser engine.
option(BUILD_SIGNIN_HELPER "Build omateams-signin, the browser sign-in helper (needs QtWebEngine)" ON)
if(BUILD_SIGNIN_HELPER)
find_package(Qt6 6.5 REQUIRED COMPONENTS WebEngineCore WebEngineQuick)
add_executable(omateams-signin
    signin/main.cpp
    signin/signin.qrc
)
target_link_libraries(omateams-signin PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::WebEngineCore Qt6::WebEngineQuick)
endif()

# Developer tool, off by default: Teams web in a QtWebEngine window with "--capture",
# which records the calling protocol (see docs/calling-protocol.md). Not used by the app.
option(BUILD_CALL_HELPER "Build omateams-capture, the Teams web protocol recorder (needs QtWebEngine)" OFF)
if(BUILD_CALL_HELPER)
find_package(Qt6 6.8 REQUIRED COMPONENTS WebEngineCore WebEngineQuick)
add_executable(omateams-capture
    call/main.cpp
    call/call.qrc
)
target_link_libraries(omateams-capture PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::WebEngineCore Qt6::WebEngineQuick
)
endif()

# cmake --install build --prefix ~/.local  (menu entry, icon, both programs)
include(GNUInstallDirs)
install(TARGETS omateams omateams-read RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
if(BUILD_SIGNIN_HELPER)
install(TARGETS omateams-signin RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
if(BUILD_CALL_HELPER)
install(TARGETS omateams-capture RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
# The menu launcher's PATH may not include the install prefix (~/.local/bin): absolute Exec.
configure_file(data/omateams.desktop.in ${CMAKE_CURRENT_BINARY_DIR}/omateams.desktop @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/omateams.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/omateams.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES data/omateams.notifyrc DESTINATION ${CMAKE_INSTALL_DATADIR}/knotifications6)

# Media pipeline check without a call (not built by default): cmake --build native/build --target omateams-offer-test
add_executable(omateams-offer-test EXCLUDE_FROM_ALL tests/offer_dump.cpp)
target_link_libraries(omateams-offer-test PRIVATE omateams_core)

# Regression tests (Qt Test, run by ctest): cmake -DBUILD_TESTING=ON, then ctest --test-dir native/build.
# With -DOMATEAMS_COVERAGE=ON the "coverage" target runs them and writes the gcovr report
# (native/build/coverage/index.html, summary on the terminal); see tests/README.md.
include(CTest)
option(OMATEAMS_COVERAGE "Compile with gcov instrumentation and add the coverage target" OFF)
if(OMATEAMS_COVERAGE)
    target_compile_options(omateams_core PUBLIC --coverage -O0 -g)
    target_link_options(omateams_core PUBLIC --coverage)
endif()
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
