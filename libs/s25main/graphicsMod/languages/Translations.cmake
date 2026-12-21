# Copyright (C) 2005 - 2026 Settlers Freaks <sf-team at siedler25.org>
#
# SPDX-License-Identifier: GPL-2.0-or-later

# Translations of the texts of the graphics mod. They are kept here (graphicsMod.pot and rttr-<language>.po) and merged
# into the template and the catalogs of external/languages. The merged files are written to the build folder, so the
# sources of external/languages stay untouched. Without msgcat the texts of the graphics mod stay English.

set(GRAPHICS_MOD_LANGUAGES_DIR ${CMAKE_CURRENT_LIST_DIR})

# potVar: name of the variable with the template, poFilesVar: name of the list of the catalogs. Both are replaced by
# the merged files.
function(merge_graphics_mod_translations potVar poFilesVar)
    find_program(GRAPHICS_MOD_MSGCAT msgcat)
    if(NOT GRAPHICS_MOD_MSGCAT)
        message(STATUS "msgcat not found: the texts of the graphics mod stay English")
        return()
    endif()
    set(outDir ${CMAKE_BINARY_DIR}/gen/languagesSrc)
    file(MAKE_DIRECTORY ${outDir})

    get_filename_component(pot ${${potVar}} ABSOLUTE)
    get_filename_component(potName ${pot} NAME)
    set(sources ${pot} ${GRAPHICS_MOD_LANGUAGES_DIR}/graphicsMod.pot)
    set(mergedPot ${outDir}/${potName})
    _merge_graphics_mod_catalog(${mergedPot} ${pot} ${GRAPHICS_MOD_LANGUAGES_DIR}/graphicsMod.pot)

    set(mergedPoFiles "")
    foreach(poFile IN LISTS ${poFilesVar})
        get_filename_component(poFile ${poFile} ABSOLUTE)
        get_filename_component(poName ${poFile} NAME)
        set(modPoFile ${GRAPHICS_MOD_LANGUAGES_DIR}/${poName})
        if(EXISTS ${modPoFile})
            _merge_graphics_mod_catalog(${outDir}/${poName} ${poFile} ${modPoFile})
            list(APPEND sources ${poFile} ${modPoFile})
        else()
            # A copy, as building the catalog updates its source (msgmerge --update)
            configure_file(${poFile} ${outDir}/${poName} COPYONLY)
        endif()
        list(APPEND mergedPoFiles ${outDir}/${poName})
    endforeach()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${sources})
    set(${potVar} ${mergedPot} PARENT_SCOPE)
    set(${poFilesVar} ${mergedPoFiles} PARENT_SCOPE)
endfunction()

# Writes output with the entries of base and those of mod that base does not have (base wins), only if it changed
function(_merge_graphics_mod_catalog output base mod)
    execute_process(COMMAND ${GRAPHICS_MOD_MSGCAT} --use-first -o ${output}.tmp ${base} ${mod}
                    RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "msgcat failed to merge ${mod} into ${base}")
    endif()
    execute_process(COMMAND ${CMAKE_COMMAND} -E copy_if_different ${output}.tmp ${output})
    file(REMOVE ${output}.tmp)
endfunction()
