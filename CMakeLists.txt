# Huginn Client — the native, TeamSpeak-style desktop client for the Huginn network.
# Copyright (C) 2026 Artemii Fedotov (n45037)
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU Affero General Public License as published
# by the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU Affero General Public License for more details.
#
# You should have received a copy of the GNU Affero General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.

cmake_minimum_required(VERSION 3.25)

option(HUGINN_VOICE "Build the WebRTC voice engine" OFF)
option(HUGINN_BUILD_TESTS "Build unit and integration tests" ON)

# The vcpkg toolchain reads these before project() installs the manifest. The
# voice feature pulls the pinned libwebrtc port; the default build stays light.
# `ports/pffft` is an overlay for a dead upstream download, not a version bump.
set(VCPKG_OVERLAY_PORTS "${CMAKE_CURRENT_SOURCE_DIR}/ports")
if(HUGINN_VOICE)
    list(APPEND VCPKG_MANIFEST_FEATURES "voice")
endif()

project(HuginnClient VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.12 REQUIRED COMPONENTS Core Gui Sql Widgets Network Svg Test WebSockets)
find_package(tomlplusplus CONFIG REQUIRED)
find_package(unofficial-sodium CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)

# qtkeychain is not built through vcpkg: its port targets Qt 5. Pin the release
# that supports Qt 6 and build a static library against our Qt.
include(FetchContent)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(BUILD_WITH_QT6 ON CACHE BOOL "" FORCE)
set(BUILD_TEST_APPLICATION OFF CACHE BOOL "" FORCE)
set(BUILD_QTQUICK_DEMO OFF CACHE BOOL "" FORCE)
set(BUILD_TRANSLATIONS OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(qtkeychain
    GIT_REPOSITORY https://github.com/frankosterfeld/qtkeychain.git
    GIT_TAG 0.18.0
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(qtkeychain)

qt_standard_project_setup()

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/SPEC_VERSION" HUGINN_SPEC_VERSION LIMIT_COUNT 1)
string(STRIP "${HUGINN_SPEC_VERSION}" HUGINN_SPEC_VERSION)
if(NOT HUGINN_SPEC_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+(-[A-Za-z0-9.-]+)?$")
    message(FATAL_ERROR "SPEC_VERSION is missing or malformed: '${HUGINN_SPEC_VERSION}'")
endif()

message(STATUS "Huginn Client ${PROJECT_VERSION}, protocol ${HUGINN_SPEC_VERSION}")

add_library(huginn-warnings INTERFACE)
target_compile_options(huginn-warnings INTERFACE
    $<$<CXX_COMPILER_ID:MSVC>:/W4;/WX;/permissive->
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall;-Wextra;-Wpedantic;-Werror>
)

# Core: protocol, API, gateway, store, session, identity, and voice. It must
# never include QtWidgets.
set(HUGINN_CORE_SOURCES
    src/core/api/api_error.h
    src/core/api/auth.cpp
    src/core/api/auth.h
    src/core/api/connect_service.cpp
    src/core/api/connect_service.h
    src/core/api/discovery.cpp
    src/core/api/discovery.h
    src/core/api/flock.cpp
    src/core/api/flock.h
    src/core/api/http_client.cpp
    src/core/api/http_client.h
    src/core/api/nest_api.cpp
    src/core/api/nest_api.h
    src/core/build_info.cpp
    src/core/build_info.h
    src/core/identity/identity.cpp
    src/core/identity/identity.h
    src/core/identity/identity_manager.cpp
    src/core/identity/identity_manager.h
    src/core/gateway/gateway_client.cpp
    src/core/gateway/gateway_client.h
    src/core/identity/mnemonic.cpp
    src/core/identity/mnemonic.h
    src/core/session/session_controller.cpp
    src/core/session/session_controller.h
    src/core/store/database.cpp
    src/core/store/database.h
    src/core/identity/secure_store.cpp
    src/core/identity/secure_store.h
    src/core/voice/voice_engine.h
    src/model/channel_tree_model.cpp
    src/model/channel_tree_model.h
    src/model/chat_model.cpp
    src/model/chat_model.h
    src/model/community_state.h
    src/model/connection_service.h
    src/model/hotkeys.cpp
    src/model/hotkeys.h
    src/model/member_list_model.cpp
    src/model/member_list_model.h
    src/model/settings.h
    src/model/voice_state.h
)

if(HUGINN_VOICE)
    find_package(unofficial-webrtc CONFIG REQUIRED)
    list(APPEND HUGINN_CORE_SOURCES src/core/voice/webrtc_voice_engine.cpp)
else()
    list(APPEND HUGINN_CORE_SOURCES src/core/voice/null_voice_engine.cpp)
endif()

add_library(huginn-core STATIC ${HUGINN_CORE_SOURCES})

target_include_directories(huginn-core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(huginn-core
    PUBLIC Qt6::Core Qt6::Network Qt6::Sql Qt6::WebSockets unofficial-sodium::sodium
    PRIVATE huginn-warnings qt6keychain nlohmann_json::nlohmann_json
)
target_compile_definitions(huginn-core PUBLIC
    HUGINN_CLIENT_VERSION="${PROJECT_VERSION}"
    HUGINN_SPEC_VERSION="${HUGINN_SPEC_VERSION}"
    HUGINN_VOICE_ENABLED=$<BOOL:${HUGINN_VOICE}>
)

if(HUGINN_VOICE)
    target_link_libraries(huginn-core PRIVATE unofficial::webrtc::webrtc)
endif()

# App support: startup, configuration, logging, crash handling, and paths.
add_library(huginn-app-support STATIC
    src/app/config.cpp
    src/app/config.h
    src/app/crash_handler.cpp
    src/app/crash_handler.h
    src/app/hotkeys/hotkey_backend.h
    src/app/hotkeys/hotkey_service.cpp
    src/app/hotkeys/hotkey_service.h
    src/app/hotkeys/key_mapping.cpp
    src/app/hotkeys/key_mapping.h
    src/app/logging.cpp
    src/app/logging.h
    src/app/paths.cpp
    src/app/paths.h
    src/app/preferences.cpp
    src/app/preferences.h
)

target_link_libraries(huginn-app-support
    PUBLIC huginn-core Qt6::Core Qt6::Gui
    PRIVATE tomlplusplus::tomlplusplus huginn-warnings
)

if(WIN32)
    target_sources(huginn-app-support PRIVATE src/app/hotkeys/windows_hotkey_backend.cpp)
    target_link_libraries(huginn-app-support PRIVATE user32)
else()
    target_sources(huginn-app-support PRIVATE src/app/hotkeys/null_hotkey_backend.cpp)
endif()

# UI: Qt Widgets only. It receives plain values and never calls core services.
add_library(huginn-ui STATIC
    src/ui/dialogs/bookmarks_dialog.cpp
    src/ui/dialogs/bookmarks_dialog.h
    src/ui/dialogs/community_dialog.cpp
    src/ui/dialogs/community_dialog.h
    src/ui/dialogs/connect_dialog.cpp
    src/ui/dialogs/connect_dialog.h
    src/ui/dialogs/identity_dialog.cpp
    src/ui/dialogs/identity_dialog.h
    src/ui/dialogs/onboarding_dialog.cpp
    src/ui/dialogs/onboarding_dialog.h
    src/ui/dialogs/settings_dialog.cpp
    src/ui/dialogs/settings_dialog.h
    src/ui/dialogs/voice_audio_dialog.cpp
    src/ui/dialogs/voice_audio_dialog.h
    src/ui/chat/chat_delegate.cpp
    src/ui/chat/chat_delegate.h
    src/ui/main_window.cpp
    src/ui/main_window.h
    src/ui/notifier.cpp
    src/ui/notifier.h
    src/ui/tree/channel_tree_delegate.cpp
    src/ui/tree/channel_tree_delegate.h
    src/ui/tree/member_list_delegate.cpp
    src/ui/tree/member_list_delegate.h
    src/ui/theme.cpp
    src/ui/theme.h
    src/ui/widgets/hotkey_capture_edit.cpp
    src/ui/widgets/hotkey_capture_edit.h
)

target_link_libraries(huginn-ui PUBLIC Qt6::Widgets Qt6::Svg PRIVATE huginn-warnings)
target_include_directories(huginn-ui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")

add_executable(huginn-client src/app/main.cpp)
target_link_libraries(huginn-client PRIVATE huginn-app-support huginn-ui huginn-warnings)

if(HUGINN_BUILD_TESTS)
    enable_testing()
    set(HUGINN_UNIT_TESTS
        test_build_info
        test_channel_tree_model
        test_chat_model
        test_config
        test_crash_report
        test_hotkeys
        test_identity
        test_identity_manager
        test_logging
        test_member_list_model
        test_preferences
        test_secure_store
        test_store
        test_voice_engine
    )
    foreach(test_name IN LISTS HUGINN_UNIT_TESTS)
        add_executable(${test_name} tests/unit/${test_name}.cpp)
        target_link_libraries(${test_name} PRIVATE huginn-app-support Qt6::Test huginn-warnings)
        add_test(NAME ${test_name} COMMAND ${test_name})
        set_tests_properties(${test_name} PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        )
    endforeach()

    add_executable(test_main_window tests/widgets/test_main_window.cpp)
    target_link_libraries(test_main_window PRIVATE huginn-ui huginn-core Qt6::Test huginn-warnings)
    target_compile_definitions(test_main_window PRIVATE
        HUGINN_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/widgets"
    )
    add_test(NAME test_main_window COMMAND test_main_window)
    set_tests_properties(test_main_window PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )

    add_executable(test_bookmarks_dialog tests/widgets/test_bookmarks_dialog.cpp)
    target_link_libraries(test_bookmarks_dialog PRIVATE huginn-ui huginn-core Qt6::Test
                              huginn-warnings)
    add_test(NAME test_bookmarks_dialog COMMAND test_bookmarks_dialog)
    set_tests_properties(test_bookmarks_dialog PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )

    add_executable(test_community_dialog tests/widgets/test_community_dialog.cpp)
    target_link_libraries(test_community_dialog PRIVATE huginn-ui huginn-core Qt6::Test
                              huginn-warnings)
    add_test(NAME test_community_dialog COMMAND test_community_dialog)
    set_tests_properties(test_community_dialog PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )

    add_executable(test_settings_dialog tests/widgets/test_settings_dialog.cpp)
    target_link_libraries(test_settings_dialog PRIVATE huginn-ui huginn-core Qt6::Test
                              huginn-warnings)
    target_compile_definitions(test_settings_dialog PRIVATE
        HUGINN_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/widgets"
    )
    add_test(NAME test_settings_dialog COMMAND test_settings_dialog)
    set_tests_properties(test_settings_dialog PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )

    add_executable(test_voice_audio_dialog tests/widgets/test_voice_audio_dialog.cpp)
    target_link_libraries(test_voice_audio_dialog PRIVATE huginn-ui huginn-core Qt6::Test
                              huginn-warnings)
    target_compile_definitions(test_voice_audio_dialog PRIVATE
        HUGINN_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/widgets"
    )
    add_test(NAME test_voice_audio_dialog COMMAND test_voice_audio_dialog)
    set_tests_properties(test_voice_audio_dialog PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )

    add_executable(test_auth tests/integration/test_auth.cpp)
    target_link_libraries(test_auth PRIVATE huginn-core Qt6::Test huginn-warnings)
    target_include_directories(test_auth PRIVATE tests/integration)
    add_test(NAME test_auth COMMAND test_auth)
    set_tests_properties(test_auth PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )

    add_executable(test_nest_api tests/integration/test_nest_api.cpp)
    target_link_libraries(test_nest_api PRIVATE huginn-core Qt6::Test huginn-warnings)
    target_include_directories(test_nest_api PRIVATE tests/integration)
    add_test(NAME test_nest_api COMMAND test_nest_api)
    set_tests_properties(test_nest_api PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )

    add_executable(test_session tests/integration/test_session.cpp)
    target_link_libraries(test_session PRIVATE huginn-core Qt6::Test Qt6::WebSockets huginn-warnings)
    target_include_directories(test_session PRIVATE tests/integration)
    add_test(NAME test_session COMMAND test_session)
    set_tests_properties(test_session PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )

    # Live smoke tests are not registered with ctest: `make live-test` boots a
    # disposable nest with short-lived access tokens and runs this binary.
    add_executable(test_live_nest tests/live/test_live_nest.cpp)
    target_link_libraries(test_live_nest PRIVATE huginn-core Qt6::Test Qt6::WebSockets
                              huginn-warnings)
    target_include_directories(test_live_nest PRIVATE tests/live)

    add_executable(test_gateway tests/integration/test_gateway.cpp)
    target_link_libraries(test_gateway PRIVATE huginn-core Qt6::Test Qt6::WebSockets huginn-warnings)
    add_test(NAME test_gateway COMMAND test_gateway)
    set_tests_properties(test_gateway PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )

    add_executable(test_flock tests/integration/test_flock.cpp)
    target_link_libraries(test_flock PRIVATE huginn-core Qt6::Test huginn-warnings)
    target_include_directories(test_flock PRIVATE tests/integration)
    add_test(NAME test_flock COMMAND test_flock)
    set_tests_properties(test_flock PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )

    add_executable(test_discovery tests/integration/test_discovery.cpp)
    target_link_libraries(test_discovery PRIVATE huginn-core Qt6::Test huginn-warnings)
    target_include_directories(test_discovery PRIVATE tests/integration)
    add_test(NAME test_discovery COMMAND test_discovery)
    set_tests_properties(test_discovery PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )

    add_executable(test_connect_dialog tests/widgets/test_connect_dialog.cpp)
    target_link_libraries(test_connect_dialog PRIVATE huginn-ui huginn-core Qt6::Test huginn-warnings)
    add_test(NAME test_connect_dialog COMMAND test_connect_dialog)
    set_tests_properties(test_connect_dialog PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )

    add_executable(test_onboarding tests/widgets/test_onboarding.cpp)
    target_link_libraries(test_onboarding PRIVATE huginn-ui huginn-core Qt6::Test huginn-warnings)
    add_test(NAME test_onboarding COMMAND test_onboarding)
    set_tests_properties(test_onboarding PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )
endif()
