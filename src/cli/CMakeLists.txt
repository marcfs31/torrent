find_package(CLI11 CONFIG REQUIRED)

# "torrent completion" prints these scripts.
foreach(script torrent.bash _torrent torrent.fish torrent.ps1)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/packaging/completions/${script})
endforeach()
file(READ ${PROJECT_SOURCE_DIR}/packaging/completions/torrent.bash bash_script)
file(READ ${PROJECT_SOURCE_DIR}/packaging/completions/_torrent zsh_script)
file(READ ${PROJECT_SOURCE_DIR}/packaging/completions/torrent.fish fish_script)
file(READ ${PROJECT_SOURCE_DIR}/packaging/completions/torrent.ps1 powershell_script)
configure_file(completion_scripts.h.in completion_scripts.h @ONLY)

add_library(torrent_cli_core STATIC common.cpp common.h completion.cpp completion.h connection.cpp connection.h get.cpp get.h manage.cpp manage.h
            parse.cpp rules.cpp terminal.cpp terminal.h)
target_link_libraries(torrent_cli_core PUBLIC torrent_engine torrent_client torrent_web CLI11::CLI11)
target_include_directories(torrent_cli_core PRIVATE ${CMAKE_CURRENT_BINARY_DIR})

add_executable(torrent_cli main.cpp)
set_target_properties(torrent_cli PROPERTIES OUTPUT_NAME torrent)
target_link_libraries(torrent_cli PRIVATE torrent_cli_core)
add_dependencies(torrent_cli torrent_service)
