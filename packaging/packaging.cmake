# Installs the programs and builds a package for the current system.
#   macOS:   .dmg holding Torrent.app and the command line program
#   Windows: installer
#   Linux:   .deb that installs to /opt/torrent, with links in /usr/bin

if(APPLE)
    set(bin_dir .)
    set(license_dir licenses)
elseif(WIN32)
    set(bin_dir ${CMAKE_INSTALL_BINDIR})
    set(license_dir licenses)
else()
    set(bin_dir ${CMAKE_INSTALL_BINDIR})
    set(license_dir ${CMAKE_INSTALL_DATADIR}/licenses)
endif()

install(TARGETS torrent_cli RUNTIME DESTINATION ${bin_dir})
install(FILES LICENSE THIRD_PARTY_NOTICES.md packaging/licenses/LGPL-3.0-only.txt
              packaging/licenses/GPL-3.0-only.txt
        DESTINATION ${license_dir})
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
        qt_generate_deploy_app_script(TARGET torrent_desktop OUTPUT_SCRIPT deploy_script NO_TRANSLATIONS)
        install(SCRIPT ${deploy_script})
    else()
        message(STATUS "Qt ${Qt6_VERSION} cannot be bundled. Packages need Qt 6.5 or later.")
    endif()
    if(UNIX AND NOT APPLE)
        install(FILES packaging/linux/torrent-desktop.desktop
                DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    endif()
endif()

set(CPACK_PACKAGE_NAME torrent)
set(CPACK_PACKAGE_VENDOR "Marc Fors")
set(CPACK_PACKAGE_CONTACT "Marc Fors <https://github.com/marcfs31/torrent>")
set(CPACK_PACKAGE_INSTALL_DIRECTORY Torrent)
set(CPACK_RESOURCE_FILE_LICENSE ${CMAKE_SOURCE_DIR}/LICENSE)
set(CPACK_VERBATIM_VARIABLES ON)
set(CPACK_OUTPUT_FILE_PREFIX ${CMAKE_BINARY_DIR}/packages)
set(CPACK_PACKAGE_FILE_NAME
    "torrent-${PROJECT_VERSION}-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")

if(APPLE)
    set(CPACK_GENERATOR DragNDrop)
    unset(CPACK_RESOURCE_FILE_LICENSE)
elseif(WIN32)
    set(CPACK_GENERATOR NSIS)
    set(CPACK_NSIS_DISPLAY_NAME Torrent)
    set(CPACK_NSIS_PACKAGE_NAME Torrent)
    set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
    set(CPACK_PACKAGE_EXECUTABLES torrent-desktop Torrent)
else()
    set(CPACK_GENERATOR DEB)
    set(CPACK_PACKAGING_INSTALL_PREFIX /opt/torrent)
    set(CPACK_DEBIAN_PACKAGE_SECTION net)
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS_PRIVATE_DIRS /opt/torrent/lib)
    set(CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA
        ${CMAKE_SOURCE_DIR}/packaging/linux/postinst;${CMAKE_SOURCE_DIR}/packaging/linux/prerm)
    set(CPACK_DEBIAN_PACKAGE_CONTROL_STRICT_PERMISSION ON)
endif()
include(CPack)
