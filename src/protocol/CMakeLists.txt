qt_add_library(torrent_protocol STATIC json.cpp json.h location.cpp location.h message_stream.cpp
               message_stream.h types.h)
target_include_directories(torrent_protocol PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(torrent_protocol PUBLIC torrent_options Qt6::Core Qt6::Network)
