# Fails when a text of the app has no translation, or a translation is left of a text that is gone.
# Needs LUPDATE, SOURCE_DIR and WORK_DIR.
file(GLOB translations ${SOURCE_DIR}/src/gui/translations/*.ts)
if(NOT translations)
    message(FATAL_ERROR "There are no translations.")
endif()
foreach(stored ${translations})
    get_filename_component(name ${stored} NAME)
    set(updated ${WORK_DIR}/${name})
    configure_file(${stored} ${updated} COPYONLY)
    execute_process(
        COMMAND ${LUPDATE} -silent ${SOURCE_DIR}/src/gui ${SOURCE_DIR}/src/client
                -I ${SOURCE_DIR}/src -locations none -ts ${updated}
        COMMAND_ERROR_IS_FATAL ANY)
    file(READ ${updated} texts)
    if(texts MATCHES "type=\"(unfinished|obsolete|vanished)\"")
        message(FATAL_ERROR "${stored} does not match the source code. Build the "
                            "update_translations target and fill in the unfinished texts.")
    endif()
endforeach()
