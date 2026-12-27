# Installs the programs and builds a package for the current system.
#   macOS:   .dmg holding Fors Torrent.app, with the other programs in its Helpers folder
#   Windows: installer
#   Linux:   .deb and .rpm that install to /opt/torrent, with links in /usr/bin, and an AppImage
#   All:     an archive with only the command line and the service, see standalone.cmake

if(APPLE)
    # The programs share the Qt libraries inside the app.
    set(bin_dir "Fors Torrent.app/Contents/Helpers")
    set(license_dir licenses)
    set_target_properties(torrent_cli torrent_service PROPERTIES
                          INSTALL_RPATH "@executable_path/../Frameworks;@executable_path/../lib")
elseif(WIN32)
    set(bin_dir ${CMAKE_INSTALL_BINDIR})
    set(license_dir licenses)
else()
    set(bin_dir ${CMAKE_INSTALL_BINDIR})
    set(license_dir ${CMAKE_INSTALL_DATADIR}/licenses)
endif()

install(TARGETS torrent_cli torrent_service RUNTIME DESTINATION ${bin_dir})
set(license_files LICENSE THIRD_PARTY_NOTICES.md packaging/licenses/LGPL-3.0-only.txt
                  packaging/licenses/GPL-3.0-only.txt)
if(UNIX AND NOT APPLE)
    list(APPEND license_files packaging/licenses/ICU.txt packaging/licenses/LGPL-2.1-only.txt
                              packaging/licenses/AppImage-runtime.txt)
endif()
install(FILES ${license_files} DESTINATION ${license_dir})
if(WIN32)
    # Puts Microsoft's C++ runtime next to the programs, for computers that do not have it.
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ${bin_dir})
    include(InstallRequiredSystemLibraries)
    if(NOT CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS)
        message(FATAL_ERROR "The C++ runtime to put in the installer was not found.")
    endif()
endif()
if(UNIX AND NOT APPLE)
    # For the other systems, "torrent completion" prints them.
    install(FILES packaging/completions/torrent.bash
            DESTINATION ${CMAKE_INSTALL_DATADIR}/bash-completion/completions RENAME torrent)
    install(FILES packaging/completions/_torrent DESTINATION ${CMAKE_INSTALL_DATADIR}/zsh/site-functions)
    install(FILES packaging/completions/torrent.fish DESTINATION ${CMAKE_INSTALL_DATADIR}/fish/vendor_completions.d)
endif()
if(VCPKG_INSTALLED_DIR)
    # Each library that vcpkg built comes with its own license text.
    install(DIRECTORY ${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/share/
            DESTINATION ${license_dir}/libraries
            FILES_MATCHING PATTERN copyright)
endif()

if(TORRENT_BUILD_GUI)
    install(TARGETS torrent_desktop
            BUNDLE DESTINATION .
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    if(Qt6_VERSION VERSION_GREATER_EQUAL 6.5)
        if(APPLE)
            set(desktop_path "Fors Torrent.app")
            set(other_paths ${bin_dir}/$<TARGET_FILE_NAME:torrent_cli>
                            ${bin_dir}/$<TARGET_FILE_NAME:torrent_service>)
        elseif(WIN32)
            set(desktop_path ${bin_dir}/$<TARGET_FILE_NAME:torrent_desktop>)
            set(other_paths ${bin_dir}/$<TARGET_FILE_NAME:torrent_cli>
                            ${bin_dir}/$<TARGET_FILE_NAME:torrent_service>)
        else()
            # The built programs know where Qt is. The installed ones only look in the package,
            # so Qt's script would not find the libraries to copy into it.
            set(desktop_path $<TARGET_FILE:torrent_desktop>)
            set(other_paths $<TARGET_FILE:torrent_cli> $<TARGET_FILE:torrent_service>)
        endif()
        list(JOIN other_paths "\" \"" other_paths)
        qt_generate_deploy_script(TARGET torrent_desktop OUTPUT_SCRIPT deploy_script CONTENT "
include(\"\${QT_DEPLOY_SUPPORT}\")
qt_deploy_runtime_dependencies(
    EXECUTABLE \"${desktop_path}\"
    ADDITIONAL_EXECUTABLES \"${other_paths}\"
    GENERATE_QT_CONF
    NO_TRANSLATIONS
    NO_COMPILER_RUNTIME)
")
        install(SCRIPT ${deploy_script})
        if(APPLE)
            # Last, because any later change to the files would break the signature.
            install(CODE "
execute_process(COMMAND \"${PROJECT_SOURCE_DIR}/packaging/macos/sign.sh\"
                        \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/${desktop_path}\"
                COMMAND_ERROR_IS_FATAL ANY)
")
        endif()
    else()
        message(STATUS "Qt ${Qt6_VERSION} cannot be bundled. Packages need Qt 6.5 or later.")
    endif()
    if(UNIX AND NOT APPLE)
        install(FILES packaging/linux/torrent-desktop.desktop
                DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
        install(FILES packaging/icons/fors-torrent.svg
                DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
                RENAME torrent-desktop.svg)
    endif()
endif()

include(packaging/standalone.cmake)

set(CPACK_PACKAGE_NAME torrent)
set(CPACK_PACKAGE_VENDOR "Marc Fors")
set(CPACK_PACKAGE_CONTACT "Marc Fors <https://github.com/marcfs31/torrent>")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Torrent download manager")
set(CPACK_PACKAGE_DESCRIPTION
    "Fors Torrent downloads torrents with a desktop app and a command line that manage the same list.")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "Fors Torrent")
# The name from before 0.8.0, so that the Windows installer still finds and replaces older versions.
set(CPACK_PACKAGE_INSTALL_REGISTRY_KEY Torrent)
set(CPACK_RESOURCE_FILE_LICENSE ${CMAKE_SOURCE_DIR}/LICENSE)
set(CPACK_VERBATIM_VARIABLES ON)
# Without this, the AppImage would also get the files that are only for the archive.
set(CPACK_MONOLITHIC_INSTALL ON)
set(CPACK_OUTPUT_FILE_PREFIX ${CMAKE_BINARY_DIR}/packages)
set(CPACK_PACKAGE_FILE_NAME
    "torrent-${PROJECT_VERSION}-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")
set(CPACK_PROJECT_CONFIG_FILE ${CMAKE_SOURCE_DIR}/packaging/cpack-options.cmake)
# CPack only passes on variables that start with its own name.
set(CPACK_TORRENT_SOURCE_DIR ${CMAKE_SOURCE_DIR})
set(CPACK_TORRENT_BINARY_DIR ${CMAKE_BINARY_DIR})
set(CPACK_TORRENT_QT_LIBRARIES ${QT6_INSTALL_PREFIX}/${QT6_INSTALL_LIBS})
set(CPACK_TORRENT_STANDALONE_NAME
    "torrent-cli-${PROJECT_VERSION}-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")

if(APPLE)
    set(CPACK_GENERATOR DragNDrop TGZ)
    set(CPACK_DMG_VOLUME_NAME "Fors Torrent")
    unset(CPACK_RESOURCE_FILE_LICENSE)
elseif(WIN32)
    set(CPACK_GENERATOR NSIS ZIP)
    set(CPACK_NSIS_DISPLAY_NAME "Fors Torrent")
    set(CPACK_NSIS_PACKAGE_NAME "Fors Torrent")
    set(CPACK_NSIS_INSTALLED_ICON_NAME "bin\\torrent-desktop.exe")
    set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
    set(CPACK_PACKAGE_EXECUTABLES torrent-desktop "Fors Torrent")
    # NSIS on Windows only finds files with backslashes in their path.
    file(TO_NATIVE_PATH ${CMAKE_SOURCE_DIR}/packaging/windows nsis_dir)
    file(TO_NATIVE_PATH ${CMAKE_SOURCE_DIR}/packaging/icons/fors-torrent.ico nsis_icon)
    set(CPACK_NSIS_MUI_ICON ${nsis_icon})
    set(CPACK_NSIS_MUI_UNIICON ${nsis_icon})
    set(CPACK_NSIS_EXTRA_INSTALL_COMMANDS "!include \"${nsis_dir}\\install.nsh\"")
    set(CPACK_NSIS_EXTRA_UNINSTALL_COMMANDS "!include \"${nsis_dir}\\uninstall.nsh\"")
else()
    # The archive comes last, because its options would stay on for the others.
    set(CPACK_GENERATOR DEB RPM External TGZ)
    set(CPACK_PACKAGING_INSTALL_PREFIX /opt/torrent)
    set(CPACK_DEBIAN_PACKAGE_SECTION net)
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
    # Qt loads OpenSSL while it runs, so the package tools cannot see that it is needed.
    set(CPACK_DEBIAN_PACKAGE_DEPENDS "libssl3 | libssl3t64, ca-certificates")
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS_PRIVATE_DIRS /opt/torrent/lib)
    set(CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA
        ${CMAKE_SOURCE_DIR}/packaging/linux/postinst;${CMAKE_SOURCE_DIR}/packaging/linux/prerm)
    set(CPACK_DEBIAN_PACKAGE_CONTROL_STRICT_PERMISSION ON)

    set(CPACK_RPM_PACKAGE_LICENSE Proprietary)
    set(CPACK_RPM_PACKAGE_DESCRIPTION ${CPACK_PACKAGE_DESCRIPTION})
    set(CPACK_RPM_PACKAGE_GROUP Applications/Internet)
    set(CPACK_RPM_PACKAGE_URL https://github.com/marcfs31/torrent)
    set(CPACK_RPM_PACKAGE_REQUIRES "libssl.so.3()(64bit), ca-certificates")
    set(CPACK_RPM_POST_INSTALL_SCRIPT_FILE ${CMAKE_SOURCE_DIR}/packaging/linux/postinst)
    set(CPACK_RPM_PRE_UNINSTALL_SCRIPT_FILE ${CMAKE_SOURCE_DIR}/packaging/linux/prerm)
    # The libraries in the package are for this app only, so it neither offers them to other
    # packages nor asks for them.
    set(CPACK_RPM_SPEC_MORE_DEFINE
"%global __provides_exclude_from ^/opt/torrent/.*$
%global __requires_exclude ^lib(Qt6|icu).*$
%global _build_id_links none")

    set(CPACK_EXTERNAL_ENABLE_STAGING ON)
    set(CPACK_EXTERNAL_PACKAGE_SCRIPT ${CMAKE_SOURCE_DIR}/packaging/linux/appimage.cmake)
endif()
include(CPack)
