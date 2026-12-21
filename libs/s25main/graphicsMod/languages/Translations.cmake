# Copyright (C) 2005 - 2026 Settlers Freaks <sf-team at siedler25.org>
#
# SPDX-License-Identifier: GPL-2.0-or-later

# Translations of the texts of the graphics mod. They are kept here (graphicsMod.pot and rttr-<language>.po) and merged
# into the template and the catalogs of external/languages. The merged files are written to the build folder, so the
# sources of external/languages stay untouched. The folder rttr has texts of RttR that external/languages does not
# translate yet, in the same form. An entry there counts only if it is translated: an empty one or a guess of msgmerge
# (fuzzy) leaves its text to the files here. Without the gettext tools the texts of the graphics mod stay English.

set(GRAPHICS_MOD_LANGUAGES_DIR ${CMAKE_CURRENT_LIST_DIR})

# potVar: name of the variable with the template, poFilesVar: name of the list of the catalogs. Both are replaced by
# the merged files.
function(merge_graphics_mod_translations potVar poFilesVar)
    find_program(GRAPHICS_MOD_MSGCAT msgcat)
    find_program(GRAPHICS_MOD_MSGATTRIB msgattrib)
    if(NOT GRAPHICS_MOD_MSGCAT OR NOT GRAPHICS_MOD_MSGATTRIB)
        message(STATUS "msgcat or msgattrib not found: the texts of the graphics mod stay English")
        return()
    endif()
    set(outDir ${CMAKE_BINARY_DIR}/gen/languagesSrc)
    file(MAKE_DIRECTORY ${outDir})

    get_filename_component(pot ${${potVar}} ABSOLUTE)
    get_filename_component(potName ${pot} NAME)
    set(modPots ${GRAPHICS_MOD_LANGUAGES_DIR}/graphicsMod.pot ${GRAPHICS_MOD_LANGUAGES_DIR}/rttr/${potName})
    set(sources ${pot} ${modPots})
    set(mergedPot ${outDir}/${potName})
    _merge_graphics_mod_catalog(${mergedPot} ${pot} ${modPots})

    set(mergedPoFiles "")
    foreach(poFile IN LISTS ${poFilesVar})
        get_filename_component(poFile ${poFile} ABSOLUTE)
        get_filename_component(poName ${poFile} NAME)
        file(GLOB modPoFiles CONFIGURE_DEPENDS ${GRAPHICS_MOD_LANGUAGES_DIR}/${poName}
             ${GRAPHICS_MOD_LANGUAGES_DIR}/rttr/${poName})
        if(modPoFiles)
            set(translated ${outDir}/${poName}.translated)
            _run_gettext_tool(${GRAPHICS_MOD_MSGATTRIB} --translated --no-fuzzy --no-obsolete -o ${translated} ${poFile})
            _merge_graphics_mod_catalog(${outDir}/${poName} ${translated} ${modPoFiles})
            file(REMOVE ${translated})
            list(APPEND sources ${poFile} ${modPoFiles})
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

function(_run_gettext_tool)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "Merging the translations failed: ${ARGN}")
    endif()
endfunction()

# Writes output with the entries of base and those of the further files that base does not have (the first one wins),
# only if it changed
function(_merge_graphics_mod_catalog output base)
    _run_gettext_tool(${GRAPHICS_MOD_MSGCAT} --use-first -o ${output}.tmp ${base} ${ARGN})
    execute_process(COMMAND ${CMAKE_COMMAND} -E copy_if_different ${output}.tmp ${output})
    file(REMOVE ${output}.tmp)
endfunction()
