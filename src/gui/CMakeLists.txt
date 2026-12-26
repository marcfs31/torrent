qt_add_library(torrent_gui STATIC
    add_dialog.cpp add_dialog.h
    app.cpp app.h
    backend.h
    details_panel.cpp details_panel.h
    file_tree.cpp file_tree.h
    format.cpp format.h
    icons.cpp icons.h
    language.cpp language.h
    limit_boxes.cpp limit_boxes.h
    limits_dialog.cpp limits_dialog.h
    login_item.cpp login_item.h
    main_window.cpp main_window.h
    notices.cpp notices.h
    preferences.cpp preferences.h
    problem_text.cpp problem_text.h
    progress_delegate.cpp progress_delegate.h
    sample_backend.cpp sample_backend.h
    schedule_editor.cpp schedule_editor.h
    service_backend.cpp service_backend.h
    settings_dialog.cpp settings_dialog.h
    single_instance.cpp single_instance.h
    theme.cpp theme.h
    torrent_model.cpp torrent_model.h
    tray.cpp tray.h
    update_check.cpp update_check.h)
target_link_libraries(torrent_gui PUBLIC torrent_client torrent_web Qt6::Widgets PRIVATE torrent_engine)

# The translations are part of the program, so packages have nothing extra to install.
# After changing texts, run the update_translations target and fill in the new ones.
set(translations)
set(translation_sources)
foreach(language es ca)
    set(source ${CMAKE_CURRENT_SOURCE_DIR}/translations/app_${language}.ts)
    set(compiled ${CMAKE_CURRENT_BINARY_DIR}/app_${language}.qm)
    add_custom_command(OUTPUT ${compiled}
        COMMAND Qt6::lrelease -silent ${source} -qm ${compiled}
        DEPENDS ${source} VERBATIM)
    # Qt's own texts, such as the ones on standard buttons.
    find_file(qtbase_${language} qtbase_${language}.qm REQUIRED NO_DEFAULT_PATH
        PATHS ${QT6_INSTALL_PREFIX}/translations ${QT6_INSTALL_PREFIX}/share/qt6/translations)
    set_source_files_properties(${qtbase_${language}} PROPERTIES
        QT_RESOURCE_ALIAS qtbase_${language}.qm)
    set_source_files_properties(${compiled} PROPERTIES QT_RESOURCE_ALIAS app_${language}.qm)
    list(APPEND translations ${compiled} ${qtbase_${language}})
    list(APPEND translation_sources ${source})
endforeach()
qt_add_resources(torrent_gui translations PREFIX /translations FILES ${translations})
add_custom_target(update_translations
    COMMAND Qt6::lupdate ${PROJECT_SOURCE_DIR}/src/gui ${PROJECT_SOURCE_DIR}/src/client
            -I ${PROJECT_SOURCE_DIR}/src -no-obsolete -locations none -ts ${translation_sources}
    VERBATIM)

qt_add_executable(torrent_desktop main.cpp)
target_link_libraries(torrent_desktop PRIVATE torrent_gui)
if(APPLE)
    set(desktop_name "Fors Torrent")
    set(icon ${PROJECT_SOURCE_DIR}/packaging/icons/fors-torrent.icns)
    target_sources(torrent_desktop PRIVATE ${icon})
    set_source_files_properties(${icon} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
else()
    set(desktop_name torrent-desktop)
endif()
if(WIN32)
    # The icon, and the name that Windows shows for the program.
    configure_file(${PROJECT_SOURCE_DIR}/packaging/windows/torrent-desktop.rc.in
                   torrent-desktop.rc @ONLY)
    target_sources(torrent_desktop PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/torrent-desktop.rc)
endif()
set_target_properties(torrent_desktop PROPERTIES
    OUTPUT_NAME ${desktop_name}
    WIN32_EXECUTABLE ON
    MACOSX_BUNDLE ON
    MACOSX_BUNDLE_INFO_PLIST ${PROJECT_SOURCE_DIR}/packaging/macos/Info.plist.in
    MACOSX_BUNDLE_BUNDLE_NAME "Fors Torrent"
    MACOSX_BUNDLE_ICON_FILE fors-torrent.icns
    MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.marcfs31.torrent"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    MACOSX_BUNDLE_COPYRIGHT "Copyright (c) 2026 Marc Fors")
