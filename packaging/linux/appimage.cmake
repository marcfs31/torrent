# CPack runs this to make the AppImage, after it installed the programs to a folder of its own.
# An AppImage is a small program, the runtime, followed by a compressed copy of that folder.

include(${CPACK_TORRENT_SOURCE_DIR}/packaging/linux/bundle-libraries.cmake)

set(app_dir ${CPACK_TEMPORARY_DIRECTORY})
set(package ${CPACK_PACKAGE_DIRECTORY}/${CPACK_PACKAGE_FILE_NAME}.AppImage)
find_program(mksquashfs mksquashfs REQUIRED)

# Every Linux desktop has these. Drivers and themes of the system use them too, so a second and
# older copy would cause problems.
bundle_libraries(${app_dir}/usr ${CPACK_TORRENT_QT_LIBRARIES}
    "^lib(stdc\\+\\+|gcc_s|z|zstd|com_err|EGL|GL|GLX|OpenGL|drm|gbm|X11|X11-xcb|xcb|wayland-.*|fontconfig|freetype|dbus-1|glib-2\\.0|gthread-2\\.0|gobject-2\\.0|gio-2\\.0|gtk-3|gdk-3|gdk_pixbuf-2\\.0|pango.*|cairo.*|atk-1\\.0|harfbuzz)\\.so")

# The files that the format wants at the top. The installed ones have paths in /opt/torrent.
file(READ ${app_dir}/usr/share/applications/torrent-desktop.desktop entry)
string(REGEX REPLACE "Exec=[^\n]*/" "Exec=" entry "${entry}")
string(REGEX REPLACE "Icon=[^\n]*" "Icon=torrent-desktop" entry "${entry}")
file(WRITE ${app_dir}/usr/share/applications/torrent-desktop.desktop "${entry}")
file(WRITE ${app_dir}/torrent-desktop.desktop "${entry}")
file(COPY ${app_dir}/usr/share/icons/hicolor/scalable/apps/torrent-desktop.svg
     DESTINATION ${app_dir})
file(CREATE_LINK torrent-desktop.svg ${app_dir}/.DirIcon SYMBOLIC)
file(CREATE_LINK usr/bin/torrent-desktop ${app_dir}/AppRun SYMBOLIC)

set(runtime ${CPACK_TOPLEVEL_DIRECTORY}/appimage-runtime)
file(DOWNLOAD https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64
     ${runtime}
     EXPECTED_HASH SHA256=2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d)
execute_process(COMMAND ${mksquashfs} ${app_dir} ${runtime}.squashfs
                        -root-owned -noappend -no-progress -quiet -comp zstd
                COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${CMAKE_COMMAND} -E cat ${runtime} ${runtime}.squashfs
                OUTPUT_FILE ${package}
                COMMAND_ERROR_IS_FATAL ANY)
file(CHMOD ${package} PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE
                                  GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
set(CPACK_EXTERNAL_BUILT_PACKAGES ${package})
