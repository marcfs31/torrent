find_package(LibtorrentRasterbar 2.1 CONFIG REQUIRED)
find_package(OpenSSL REQUIRED)

add_library(torrent_engine STATIC engine.cpp engine.h rules.cpp rules.h
    text.cpp text.h watched_folder.cpp watched_folder.h)
target_include_directories(torrent_engine PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(torrent_engine PUBLIC torrent_options PRIVATE LibtorrentRasterbar::torrent-rasterbar OpenSSL::Crypto)
