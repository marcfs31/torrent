find_package(CLI11 CONFIG REQUIRED)

add_executable(torrent_cli main.cpp)
set_target_properties(torrent_cli PROPERTIES OUTPUT_NAME torrent)
target_link_libraries(torrent_cli PRIVATE torrent_engine CLI11::CLI11)
