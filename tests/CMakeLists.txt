find_package(Catch2 3 CONFIG REQUIRED)
find_package(LibtorrentRasterbar 2.1 CONFIG REQUIRED)
include(Catch)

add_executable(engine_tests engine_test.cpp cli_test.cpp rule_runner_test.cpp rules_test.cpp text_test.cpp
    watched_folder_test.cpp seeder.cpp seeder.h)
target_link_libraries(engine_tests PRIVATE torrent_engine LibtorrentRasterbar::torrent-rasterbar Catch2::Catch2WithMain)
target_compile_definitions(engine_tests PRIVATE TORRENT_CLI="$<TARGET_FILE:torrent_cli>")
add_dependencies(engine_tests torrent_cli)
catch_discover_tests(engine_tests PROPERTIES TIMEOUT 90)

add_executable(service_tests service_main.cpp service_test.cpp completion_test.cpp manage_test.cpp protocol_test.cpp
               web_link_test.cpp seeder.cpp seeder.h website.cpp website.h)
target_link_libraries(service_tests PRIVATE torrent_cli_core torrent_service_core
                      LibtorrentRasterbar::torrent-rasterbar Catch2::Catch2)
target_compile_definitions(service_tests PRIVATE
    TORRENT_CLI="$<TARGET_FILE:torrent_cli>"
    TORRENT_SERVICE_PROGRAM="$<TARGET_FILE:torrent_service>")
add_dependencies(service_tests torrent_cli torrent_service)
catch_discover_tests(service_tests PROPERTIES TIMEOUT 120)

if(TORRENT_BUILD_GUI)
    add_executable(gui_tests app_test.cpp gui_test.cpp language_test.cpp update_test.cpp window_download_test.cpp
                   offline_settings.h seeder.cpp seeder.h)
    target_link_libraries(gui_tests PRIVATE torrent_gui torrent_service_core
                          LibtorrentRasterbar::torrent-rasterbar Catch2::Catch2)
    target_compile_definitions(gui_tests PRIVATE
        TORRENT_DESKTOP="$<TARGET_FILE:torrent_desktop>"
        TORRENT_SERVICE_PROGRAM="$<TARGET_FILE:torrent_service>")
    add_dependencies(gui_tests torrent_desktop torrent_service)
    catch_discover_tests(gui_tests PROPERTIES TIMEOUT 120)

    if(APPLE)
        # The other tests run without windows, where there is no light or dark theme.
        add_test(NAME "The theme changes the colors on macOS, and back" COMMAND gui_tests "[macos]")
        set_tests_properties("The theme changes the colors on macOS, and back" PROPERTIES
            ENVIRONMENT QT_QPA_PLATFORM=cocoa TIMEOUT 60)
    endif()

    add_test(NAME "every text is translated"
        COMMAND ${CMAKE_COMMAND} -D LUPDATE=$<TARGET_FILE:Qt6::lupdate>
                -D SOURCE_DIR=${PROJECT_SOURCE_DIR} -D WORK_DIR=${CMAKE_CURRENT_BINARY_DIR}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/check_translations.cmake)
    set_tests_properties("every text is translated" PROPERTIES TIMEOUT 60)

    add_test(NAME "desktop app opens its window" COMMAND torrent_desktop --smoke-test)
    set_tests_properties("desktop app opens its window" PROPERTIES TIMEOUT 60)
    if(UNIX AND NOT APPLE)
        set_tests_properties("desktop app opens its window" PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
    endif()
endif()
