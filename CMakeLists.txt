cmake_minimum_required(VERSION 3.22)

if(TORRENT_BUILD_TESTS)
    list(APPEND VCPKG_MANIFEST_FEATURES tests)
endif()

project(torrent VERSION 0.12.1 DESCRIPTION "Torrent download manager" LANGUAGES CXX)

option(TORRENT_BUILD_GUI "Build the desktop app" ON)
option(TORRENT_BUILD_TESTS "Build the tests" OFF)
option(TORRENT_SANITIZE "Build with address and undefined behavior sanitizers" OFF)
option(TORRENT_WERROR "Treat warnings as errors" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

include(GNUInstallDirs)

add_library(torrent_options INTERFACE)
target_compile_definitions(torrent_options INTERFACE TORRENT_APP_VERSION="${PROJECT_VERSION}")
if(MSVC)
    target_compile_options(torrent_options INTERFACE /W4 /utf-8 /permissive- $<$<BOOL:${TORRENT_WERROR}>:/WX>)
    target_compile_definitions(torrent_options INTERFACE NOMINMAX _WIN32_WINNT=0x0A00)
else()
    target_compile_options(torrent_options INTERFACE -Wall -Wextra $<$<BOOL:${TORRENT_WERROR}>:-Werror>)
endif()
if(TORRENT_SANITIZE)
    target_compile_options(torrent_options INTERFACE -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
    target_link_options(torrent_options INTERFACE -fsanitize=address,undefined)
endif()

# All programs go in one folder, because the clients look for the service next to themselves.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/bin)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Network)
qt_standard_project_setup()

add_subdirectory(src/engine)
add_subdirectory(src/protocol)
add_subdirectory(src/client)
add_subdirectory(src/web)
add_subdirectory(src/service)
add_subdirectory(src/cli)
if(TORRENT_BUILD_GUI)
    find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets LinguistTools)
    add_subdirectory(src/gui)
endif()
if(TORRENT_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

include(packaging/packaging.cmake)
