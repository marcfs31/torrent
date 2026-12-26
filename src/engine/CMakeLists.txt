find_package(LibtorrentRasterbar 2.1 CONFIG REQUIRED)
find_package(OpenSSL REQUIRED)

add_library(torrent_engine STATIC engine.cpp engine.h rules.cpp rules.h
    text.cpp text.h watched_folder.cpp watched_folder.h)
target_include_directories(torrent_engine PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(torrent_engine PUBLIC torrent_options PRIVATE LibtorrentRasterbar::torrent-rasterbar OpenSSL::Crypto)
if(UNIX AND NOT APPLE)
    # libtorrent brings its own OpenSSL, and Qt loads the one of the system. Without this, the
    # system's OpenSSL can call into the other one, and then secure connections crash. That happened
    # with the Qt of Ubuntu 24.04, not with the one in the packages.
    target_link_options(torrent_engine INTERFACE "LINKER:--exclude-libs,libcrypto.a:libssl.a")
endif()
