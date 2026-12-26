qt_add_library(torrent_gui STATIC main_window.cpp main_window.h)
target_link_libraries(torrent_gui PUBLIC torrent_engine Qt6::Widgets)

qt_add_executable(torrent_desktop main.cpp)
target_link_libraries(torrent_desktop PRIVATE torrent_gui)
# The command line program is called "torrent", and Windows file names ignore case.
if(APPLE)
    set(desktop_name Torrent)
else()
    set(desktop_name torrent-desktop)
endif()
set_target_properties(torrent_desktop PROPERTIES
    OUTPUT_NAME ${desktop_name}
    WIN32_EXECUTABLE ON
    MACOSX_BUNDLE ON
    MACOSX_BUNDLE_BUNDLE_NAME "Torrent"
    MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.marcfs31.torrent"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    MACOSX_BUNDLE_COPYRIGHT "Copyright (c) 2026 Marc Fors")
