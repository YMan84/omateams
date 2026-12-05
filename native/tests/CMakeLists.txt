# Regression tests: one Qt Test executable per module, registered with ctest.
find_package(Qt6 REQUIRED COMPONENTS Test)

function(omateams_test name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE omateams_core omawarp_testing Qt6::Test)
    target_compile_definitions(${name} PRIVATE OMATEAMS_QML_DIR="${CMAKE_SOURCE_DIR}/qml" OMATEAMS_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
    add_test(NAME ${name} COMMAND ${name})
    # No display needed (CI runs headless); the content tests render HTML with QTextDocument.
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

omateams_test(tst_content)
omateams_test(tst_chatparser)
omateams_test(tst_trouterframes)
omateams_test(tst_calljson)
omateams_test(tst_sdpdialect)
omateams_test(tst_caches)
omateams_test(tst_teamsclient)
omateams_test(tst_oauth)
omateams_test(tst_websignin)
omateams_test(tst_signinhelper)
omateams_test(tst_theme)
omateams_test(tst_connection)
omateams_test(tst_preferences)
omateams_test(tst_agentlauncher)
omateams_test(tst_chatreader)
omateams_test(tst_chatrows)
omateams_test(tst_startrequest)
omateams_test(tst_notifier)
omateams_test(tst_messagestore)
omateams_test(tst_historycrawler)
omateams_test(tst_emojicatalog)
omateams_test(tst_markdownhighlighter)
omateams_test(tst_window)
omateams_test(tst_chatexclusions)
omateams_test(tst_fileuploader)
omateams_test(tst_composer)
omateams_test(tst_presence)
omateams_test(tst_callengine)
omateams_test(tst_mediadevices)
omateams_test(tst_settingspage)
omateams_test(tst_imageviewer)
# The same on a 2x screen: a picture pixel is a screen pixel.
add_test(NAME tst_imageviewer_2x COMMAND tst_imageviewer)
set_tests_properties(tst_imageviewer_2x PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=2")
omateams_test(tst_desktopintegration)

# Every QML file must at least parse (qmllint fails on syntax errors; its many
# unqualified-access warnings about the `backend` context object are tolerated).
find_program(QMLLINT_EXECUTABLE NAMES qmllint qmllint6 HINTS "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_BINS}" /usr/lib/qt6/bin)
if(QMLLINT_EXECUTABLE)
    file(GLOB OMATEAMS_QML_FILES ${CMAKE_SOURCE_DIR}/qml/*.qml)
    add_test(NAME qml_syntax COMMAND ${QMLLINT_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/qml -I ${CMAKE_BINARY_DIR}/qml ${OMATEAMS_QML_FILES})
else()
    message(STATUS "qmllint not found: the qml_syntax test is not registered")
endif()
omateams_test(tst_backendlogic)
omateams_test(tst_models)
omateams_test(tst_statecache)
omateams_test(tst_demo)
omateams_test(tst_showcase)
# The repository's made-up company, read whole (showcase/).
target_compile_definitions(tst_showcase PRIVATE OMATEAMS_SHOWCASE_DIR="${CMAKE_SOURCE_DIR}/../showcase")

# Coverage report of src/ from the tests above: cmake --build build --target coverage
if(OMATEAMS_COVERAGE)
    find_program(GCOVR_EXECUTABLE gcovr)
    if(NOT GCOVR_EXECUTABLE)
        message(WARNING "gcovr not found: the coverage target is not available (pacman -S gcovr, or pip install gcovr)")
    else()
        add_custom_target(coverage
            COMMAND ${CMAKE_CTEST_COMMAND} --output-on-failure
            COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/coverage
            COMMAND ${GCOVR_EXECUTABLE} --root ${CMAKE_SOURCE_DIR} --filter ${CMAKE_SOURCE_DIR}/src/
                    --print-summary --txt ${CMAKE_BINARY_DIR}/coverage/summary.txt
                    --html-details ${CMAKE_BINARY_DIR}/coverage/index.html
                    --xml ${CMAKE_BINARY_DIR}/coverage/coverage.xml
                    ${CMAKE_BINARY_DIR}
            WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
            DEPENDS tst_content tst_chatparser tst_trouterframes tst_calljson tst_sdpdialect tst_caches tst_teamsclient tst_oauth tst_websignin tst_chatexclusions tst_fileuploader tst_composer tst_presence tst_callengine tst_mediadevices tst_settingspage tst_imageviewer tst_backendlogic tst_models tst_statecache tst_demo
            COMMENT "Running the tests and writing coverage/index.html")
    endif()
endif()
