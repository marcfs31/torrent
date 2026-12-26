# Copies the system libraries that the programs in a folder need into its lib folder, for packages
# that cannot ask the system to install them.

# Libraries that belong to glibc have to come from the system, in every package.
set(glibc_libraries "^(ld-linux.*|lib(c|m|dl|rt|pthread|resolv|util|anl))\\.so")

# folder: holds bin, lib and plugins
# qt_libraries: where the Qt that the programs were built with keeps its libraries
# system_libraries: a regular expression for the names of more libraries to leave to the system
function(bundle_libraries folder qt_libraries system_libraries)
    find_program(patchelf patchelf REQUIRED)
    file(GLOB programs ${folder}/bin/torrent*)
    file(GLOB_RECURSE libraries ${folder}/lib/*.so* ${folder}/plugins/*.so)
    file(GET_RUNTIME_DEPENDENCIES
         EXECUTABLES ${programs}
         LIBRARIES ${libraries}
         DIRECTORIES ${qt_libraries}
         PRE_EXCLUDE_REGEXES ${glibc_libraries} ${system_libraries}
         RESOLVED_DEPENDENCIES_VAR found)
    foreach(library IN LISTS found)
        cmake_path(IS_PREFIX folder ${library} NORMALIZE already_there)
        if(already_there)
            continue()
        endif()
        cmake_path(GET library FILENAME name)
        file(REAL_PATH ${library} real_library)
        file(COPY_FILE ${real_library} ${folder}/lib/${name})
        execute_process(COMMAND ${patchelf} --set-rpath $ORIGIN ${folder}/lib/${name}
                        COMMAND_ERROR_IS_FATAL ANY)
        # Debian and Ubuntu keep the license of each package here.
        cmake_path(GET real_library FILENAME real_name)
        execute_process(COMMAND dpkg-query --search "*/${real_name}"
                        OUTPUT_VARIABLE owner ERROR_QUIET)
        if(owner MATCHES "^([^:,]+)")
            set(package ${CMAKE_MATCH_1})
            configure_file(/usr/share/doc/${package}/copyright
                           ${folder}/share/licenses/libraries/${package}/copyright COPYONLY)
        endif()
        message(STATUS "Bundled ${name}")
    endforeach()
endfunction()
