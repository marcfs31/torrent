qt_add_library(torrent_web STATIC web_link.cpp web_link.h)
target_include_directories(torrent_web PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(torrent_web PUBLIC torrent_options Qt6::Core Qt6::Network)
