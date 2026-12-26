qt_add_library(torrent_client STATIC client.cpp client.h)
target_link_libraries(torrent_client PUBLIC torrent_protocol)
