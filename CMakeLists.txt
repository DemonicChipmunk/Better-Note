cmake_minimum_required(VERSION 3.20)

project(bnote
    VERSION 0.1.0
    DESCRIPTION "bnote command line tool"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Default to a Release build for single-config generators when none is given.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(BNOTE_BUILD_TESTS "Build the unit tests" ON)

function(bnote_set_warnings target)
    target_compile_options(${target}
        PRIVATE
            $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive->
            $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wpedantic>
    )
endfunction()

# The terminal, file storage and uninstall code differ per platform. Each has a
# *_windows.cpp and a *_posix.cpp file, and only the one for this platform is built.
if(WIN32)
    set(BNOTE_PLATFORM_SOURCES
        src/app/uninstall_windows.cpp
        src/storage/document_store_windows.cpp
        src/terminal/terminal_windows.cpp)
else()
    find_package(Threads REQUIRED)
    set(BNOTE_PLATFORM_SOURCES
        src/app/uninstall_posix.cpp
        src/storage/document_store_posix.cpp
        src/terminal/terminal_posix.cpp)
endif()

# All application logic lives in a library so the tests can link against it.
add_library(bnote_core STATIC
    ${BNOTE_PLATFORM_SOURCES}
    src/app/file_deletion.cpp
    src/app/session.cpp
    src/app/uninstall.cpp
    src/cli/command_line.cpp
    src/cli/controls.cpp
    src/editor/editor.cpp
    src/editor/highlights.cpp
    src/editor/layout.cpp
    src/editor/text_buffer.cpp
    src/editor/viewport.cpp
    src/history/line_diff.cpp
    src/history/version_history.cpp
    src/input/key_decoder.cpp
    src/render/renderer.cpp
    src/storage/autosave_policy.cpp
    src/storage/document_file.cpp
    src/storage/document_name.cpp
    src/storage/open_targets.cpp
    src/storage/recent_files.cpp
    src/storage/settings.cpp
    src/storage/version_number.cpp
    src/terminal/console_keys.cpp
    src/text/utf8.cpp
)
target_include_directories(bnote_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
if(NOT WIN32)
    target_link_libraries(bnote_core PUBLIC Threads::Threads)
endif()
bnote_set_warnings(bnote_core)

add_executable(bnote src/main.cpp)
target_link_libraries(bnote PRIVATE bnote_core)
bnote_set_warnings(bnote)

if(BNOTE_BUILD_TESTS)
    include(FetchContent)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.zip
    )
    FetchContent_MakeAvailable(googletest)

    enable_testing()
    include(GoogleTest)

    add_executable(bnote_tests
        tests/app/file_deletion_test.cpp
        tests/app/session_test.cpp
        tests/app/uninstall_test.cpp
        tests/cli/command_line_test.cpp
        tests/cli/controls_test.cpp
        tests/editor/editor_scrolling_test.cpp
        tests/editor/editor_test.cpp
        tests/editor/editor_wrap_test.cpp
        tests/editor/highlights_test.cpp
        tests/editor/layout_test.cpp
        tests/editor/text_buffer_test.cpp
        tests/editor/viewport_test.cpp
        tests/history/line_diff_test.cpp
        tests/history/version_history_test.cpp
        tests/input/key_decoder_test.cpp
        tests/render/renderer_test.cpp
        tests/storage/autosave_policy_test.cpp
        tests/storage/document_file_test.cpp
        tests/storage/document_name_test.cpp
        tests/storage/document_store_test.cpp
        tests/storage/open_targets_test.cpp
        tests/storage/recent_files_test.cpp
        tests/storage/settings_test.cpp
        tests/storage/version_number_test.cpp
        tests/terminal/console_keys_test.cpp
        tests/text/utf8_test.cpp
    )
    target_link_libraries(bnote_tests PRIVATE bnote_core GTest::gtest_main)
    bnote_set_warnings(bnote_tests)
    gtest_discover_tests(bnote_tests)
endif()
