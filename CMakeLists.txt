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

project(HuginnClient VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(HUGINN_VOICE "Build the WebRTC voice engine" OFF)
option(HUGINN_BUILD_TESTS "Build unit and integration tests" ON)

if(HUGINN_VOICE)
    message(FATAL_ERROR "The WebRTC voice engine is added in C02; build with -DHUGINN_VOICE=OFF")
endif()

find_package(Qt6 6.12 REQUIRED COMPONENTS Core Gui Widgets Network Svg Test)
find_package(tomlplusplus CONFIG REQUIRED)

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
# never include QtWidgets. Only build_info and the voice interface exist in C01.
add_library(huginn-core STATIC
    src/core/build_info.cpp
    src/core/build_info.h
    src/core/voice/null_voice_engine.cpp
    src/core/voice/voice_engine.h
)

target_include_directories(huginn-core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(huginn-core PUBLIC Qt6::Core PRIVATE huginn-warnings)
target_compile_definitions(huginn-core PUBLIC
    HUGINN_CLIENT_VERSION="${PROJECT_VERSION}"
    HUGINN_SPEC_VERSION="${HUGINN_SPEC_VERSION}"
    HUGINN_VOICE_ENABLED=$<BOOL:${HUGINN_VOICE}>
)

# App support: startup, configuration, logging, crash handling, and paths.
add_library(huginn-app-support STATIC
    src/app/config.cpp
    src/app/config.h
    src/app/crash_handler.cpp
    src/app/crash_handler.h
    src/app/logging.cpp
    src/app/logging.h
    src/app/paths.cpp
    src/app/paths.h
)

target_link_libraries(huginn-app-support
    PUBLIC huginn-core Qt6::Core
    PRIVATE tomlplusplus::tomlplusplus huginn-warnings
)

# UI: Qt Widgets only. It receives plain values and never calls core services.
add_library(huginn-ui STATIC
    src/ui/main_window.cpp
    src/ui/main_window.h
)

target_link_libraries(huginn-ui PUBLIC Qt6::Widgets Qt6::Svg PRIVATE huginn-warnings)
target_include_directories(huginn-ui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")

add_executable(huginn-client src/app/main.cpp)
target_link_libraries(huginn-client PRIVATE huginn-app-support huginn-ui huginn-warnings)

if(HUGINN_BUILD_TESTS)
    enable_testing()
    set(HUGINN_UNIT_TESTS
        test_build_info
        test_config
        test_crash_report
        test_logging
    )
    foreach(test_name IN LISTS HUGINN_UNIT_TESTS)
        add_executable(${test_name} tests/unit/${test_name}.cpp)
        target_link_libraries(${test_name} PRIVATE huginn-app-support Qt6::Test huginn-warnings)
        add_test(NAME ${test_name} COMMAND ${test_name})
        set_tests_properties(${test_name} PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        )
    endforeach()
endif()
