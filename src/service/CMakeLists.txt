find_package(SQLite3 REQUIRED)

qt_add_library(torrent_service_core STATIC database.cpp database.h service.cpp service.h)
target_link_libraries(torrent_service_core PUBLIC torrent_engine torrent_protocol torrent_web
                      PRIVATE SQLite::SQLite3)

qt_add_executable(torrent_service main.cpp)
target_link_libraries(torrent_service PRIVATE torrent_service_core)
# Not a console program on Windows, where that would open a window. It is not an app on macOS.
set_target_properties(torrent_service PROPERTIES OUTPUT_NAME torrent-service WIN32_EXECUTABLE ON
                      MACOSX_BUNDLE OFF)
