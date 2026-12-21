# Copyright (C) 2005 - 2026 Settlers Freaks <sf-team at siedler25.org>
#
# SPDX-License-Identifier: GPL-2.0-or-later

# Footer of the menus (graphicsMod/ui/UiFooter), included by libs/s25main/CMakeLists.txt after RTTR_GRAPHICS_MOD_BUILD
# is known: the header with the number of the build and the header with the time of the build.
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/graphicsMod/ui/UiFooterBuild.h.cmake graphicsModBuild.h @ONLY)
# Time of the build in the same footer: written again in a build in which a source of the game or of the core of the
# graphics mod changed, so a build with nothing to do stays without work
set(GRAPHICS_MOD_BUILD_TIME_H ${CMAKE_CURRENT_BINARY_DIR}/graphicsModBuildTime.h)
add_custom_command(OUTPUT ${GRAPHICS_MOD_BUILD_TIME_H}
    COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR}/graphicsMod/ui/UiFooterBuildTime.h.cmake
            -DOUT=${GRAPHICS_MOD_BUILD_TIME_H} -P ${CMAKE_CURRENT_SOURCE_DIR}/graphicsMod/ui/UiFooterBuildTime.cmake
    DEPENDS ${s25Main_SRCS} ${GRAPHICS_MOD_CORE_SRCS} ${GRAPHICS_MOD_GLSL}
            ${CMAKE_CURRENT_SOURCE_DIR}/graphicsMod/ui/UiFooterBuildTime.h.cmake
            ${CMAKE_CURRENT_SOURCE_DIR}/graphicsMod/ui/UiFooterBuildTime.cmake
    COMMENT "Writing the time of the build of the graphics mod"
    VERBATIM)
target_sources(s25Main PRIVATE ${GRAPHICS_MOD_BUILD_TIME_H})
