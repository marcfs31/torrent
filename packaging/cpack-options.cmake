# CPack reads this before each kind of package it makes, with CPACK_GENERATOR set to that kind.

if(CPACK_GENERATOR MATCHES "^(TGZ|ZIP)$")
    set(CPACK_INSTALL_CMAKE_PROJECTS "${CPACK_TORRENT_BINARY_DIR};torrent;standalone;/")
    set(CPACK_PACKAGE_FILE_NAME "${CPACK_TORRENT_STANDALONE_NAME}")
    set(CPACK_PACKAGING_INSTALL_PREFIX /)
elseif(CPACK_GENERATOR STREQUAL External)
    set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
endif()
