find_package(CLI11 CONFIG REQUIRED)

add_library(torrent_cli_core STATIC common.cpp common.h connection.cpp connection.h get.cpp get.h manage.cpp manage.h
            parse.cpp rules.cpp terminal.cpp terminal.h)
target_link_libraries(torrent_cli_core PUBLIC torrent_engine torrent_client CLI11::CLI11)

add_executable(torrent_cli main.cpp)
set_target_properties(torrent_cli PROPERTIES OUTPUT_NAME torrent)
target_link_libraries(torrent_cli PRIVATE torrent_cli_core)
add_dependencies(torrent_cli torrent_service)
