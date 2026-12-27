# The command line and the service without the desktop app, as an archive to unpack anywhere.
# Nothing here is part of a normal installation, only of the component called standalone.

if(APPLE)
    set(tls_plugin libqsecuretransportbackend.dylib)
elseif(WIN32)
    set(tls_plugin qschannelbackend.dll)
else()
    set(tls_plugin libqopensslbackend.so)
endif()
set(standalone COMPONENT standalone EXCLUDE_FROM_ALL)

install(TARGETS torrent_cli torrent_service RUNTIME DESTINATION bin ${standalone})
install(IMPORTED_RUNTIME_ARTIFACTS Qt6::Core Qt6::Network
        RUNTIME DESTINATION bin ${standalone}
        LIBRARY DESTINATION lib ${standalone}
        FRAMEWORK DESTINATION lib ${standalone})
# For downloads over https.
install(FILES ${QT6_INSTALL_PREFIX}/${QT6_INSTALL_PLUGINS}/tls/${tls_plugin}
        DESTINATION plugins/tls ${standalone})
file(WRITE ${PROJECT_BINARY_DIR}/standalone/qt.conf "[Paths]\nPrefix = ..\n")
install(FILES ${PROJECT_BINARY_DIR}/standalone/qt.conf DESTINATION bin ${standalone})

install(FILES ${license_files} DESTINATION share/licenses ${standalone})
if(VCPKG_INSTALLED_DIR)
    install(DIRECTORY ${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/share/
            DESTINATION share/licenses/libraries ${standalone}
            FILES_MATCHING PATTERN copyright)
endif()
if(WIN32)
    install(PROGRAMS ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS} DESTINATION bin ${standalone})
elseif(APPLE)
    install(CODE "
execute_process(COMMAND \"${PROJECT_SOURCE_DIR}/packaging/macos/sign.sh\"
                        \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}\"
                COMMAND_ERROR_IS_FATAL ANY)
" ${standalone})
else()
    install(CODE "
include(\"${PROJECT_SOURCE_DIR}/packaging/linux/bundle-libraries.cmake\")
bundle_libraries(\"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}\"
                 \"${QT6_INSTALL_PREFIX}/${QT6_INSTALL_LIBS}\" \"\")
" ${standalone})
endif()
