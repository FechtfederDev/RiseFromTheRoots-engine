# Copyright (C) 2005 - 2025 Settlers Freaks <sf-team at siedler25.org>
#
# SPDX-License-Identifier: GPL-2.0-or-later

find_package(BZip2 1.0.6 REQUIRED)
gather_dll(BZIP2)

# Capture mode (--control): an external harness drives the game deterministically via a Unix socket.
# Needs zlib (PNG output) and the header-only Boost.JSON (Boost >= 1.75).
# Off: CaptureControlDisabled.cpp is built instead and --control reports that the mode is not available.
option(RTTR_CAPTURE_MODE "Build the capture mode (--control <socket>)" OFF)
if(RTTR_CAPTURE_MODE)
    if(Boost_VERSION_MAJOR EQUAL 1 AND Boost_VERSION_MINOR LESS 75)
        message(FATAL_ERROR "RTTR_CAPTURE_MODE requires Boost >= 1.75 (Boost.JSON)")
    endif()
    find_package(ZLIB REQUIRED)
endif()

# HD graphics (--hd <package>): replacement textures per graphic, loaded from PNG files. Needs zlib.
# Off: --hd reports that PNG files cannot be loaded.
option(RTTR_HD_ASSETS "Build support for HD graphics packages (--hd <folder>, needs zlib)" OFF)
if(RTTR_HD_ASSETS)
    find_package(ZLIB REQUIRED)
endif()

# World look (--look <package>): the game world is post-processed with GLSL shaders from a look package.
# Needs no library, only OpenGL framebuffer objects and shaders at runtime (else the world is drawn as before).
# Off: --look reports that it is not available.
option(RTTR_WORLD_LOOK "Build support for world look packages (--look <folder>, GLSL post-processing)" OFF)

# Water surface (graphicsMod/WaterSurface): water terrain drawn with a GLSL shader instead of the animated texture,
# shown together with the world look (needs RTTR_WORLD_LOOK to be switched on in game). Needs no library.
# Off: water is always drawn with the original texture.
option(RTTR_WATER_SHADER "Build the water surface shader (shown with the world look)" OFF)

# Terrain surface (graphicsMod/TerrainSurface): land, mountains and snow drawn with a GLSL shader (large scale variation,
# soft transitions between terrains), shown together with the world look. Needs no library.
# Off: terrain is always drawn with the original textures and edges.
option(RTTR_TERRAIN_SHADER "Build the terrain surface shader (shown with the world look)" OFF)

# Lava surface (graphicsMod/LavaSurface): lava drawn with a GLSL shader instead of the animated texture (flowing crust
# with glowing cracks, a charred seam on the ground), shown together with the world look. Needs no library.
# Off: lava is always drawn with the original texture and edges.
option(RTTR_LAVA_SHADER "Build the lava surface shader (shown with the world look)" OFF)

# Ground decoration (graphicsMod/GroundDecoration): fine tufts of grass, flowers, pebbles, cracks drawn procedurally by a
# GLSL shader on top of the terrain, shown together with the world look. Needs no library and no graphics.
# Off: the terrain is drawn without decoration.
option(RTTR_GROUND_DECORATION "Build the ground decoration shader (shown with the world look)" OFF)

# Soft roads (graphicsMod/SoftRoads): roads drawn by a GLSL shader with rounded bends, soft edges and a procedural
# material from the colors of the original road textures, shown together with the world look. Needs no library.
# Off: the roads are drawn with the original textures.
option(RTTR_SOFT_ROADS "Build the soft roads shader (shown with the world look)" OFF)

set(SOURCES_SUBDIRS )
macro(AddDirectory dir)
    file(GLOB SUB_FILES CONFIGURE_DEPENDS ${dir}/*.cpp ${dir}/*.h ${dir}/*.hpp ${dir}/*.tpp)
    set(SOURCES_SUBDIRS ${SOURCES_SUBDIRS} ${SUB_FILES})
    source_group(${dir} FILES ${SUB_FILES})
endmacro()

AddDirectory(addons)
AddDirectory(ai)
AddDirectory(ai/aijh)
AddDirectory(animation)
AddDirectory(buildings)
AddDirectory(controls)
AddDirectory(desktops)
AddDirectory(drivers)
AddDirectory(factories)
AddDirectory(figures)
AddDirectory(gameData)
AddDirectory(gameTypes)
AddDirectory(graphicsMod)
AddDirectory(graphicsMod/apron)
AddDirectory(graphicsMod/assetViewer)
AddDirectory(graphicsMod/colourbalance)
AddDirectory(graphicsMod/borderband)
AddDirectory(graphicsMod/chronicle)
AddDirectory(graphicsMod/course)
AddDirectory(graphicsMod/clouds)
AddDirectory(graphicsMod/fade)
AddDirectory(graphicsMod/flagpace)
AddDirectory(graphicsMod/farview)
AddDirectory(graphicsMod/frame)
AddDirectory(graphicsMod/lavafoot)
AddDirectory(graphicsMod/lavaglow)
AddDirectory(graphicsMod/maplook)
AddDirectory(graphicsMod/millsails)
AddDirectory(graphicsMod/overview)
AddDirectory(graphicsMod/wind)
AddDirectory(graphicsMod/postcards)
AddDirectory(graphicsMod/roadglow)
AddDirectory(graphicsMod/roadtraffic)
AddDirectory(graphicsMod/terrain)
AddDirectory(graphicsMod/ui)
AddDirectory(graphicsMod/water)
AddDirectory(graphicsMod/zoom)
AddDirectory(hd)
AddDirectory(helpers)
AddDirectory(ingameWindows)
AddDirectory(lua)
AddDirectory(mapGenerator)
AddDirectory(network)
AddDirectory(nodeObjs)
AddDirectory(notifications)
AddDirectory(ogl)
AddDirectory(pathfinding)
AddDirectory(postSystem)
AddDirectory(random)
AddDirectory(resources)
AddDirectory(texturePacks)
AddDirectory(world)
file(GLOB SOURCES_OTHER CONFIGURE_DEPENDS *.cpp *.h)
if(RTTR_CAPTURE_MODE)
    list(REMOVE_ITEM SOURCES_OTHER ${CMAKE_CURRENT_SOURCE_DIR}/CaptureControlDisabled.cpp)
else()
    list(REMOVE_ITEM SOURCES_OTHER ${CMAKE_CURRENT_SOURCE_DIR}/CaptureControl.cpp)
endif()
source_group(other FILES ${SOURCES_OTHER})

set(s25Main_SRCS
    ${SOURCES_OTHER}
    ${SOURCES_SUBDIRS}
)

# Core of the graphics mod (graphicsMod/core: GL helpers, post chain, noise, frame profiler, geometry): a library of
# its own without the include paths of s25main, so a file there that includes a header of the game does not compile.
# It needs only the standard library, glad and Boost.
file(GLOB GRAPHICS_MOD_CORE_SRCS CONFIGURE_DEPENDS graphicsMod/core/*.cpp graphicsMod/core/*.h)
source_group(graphicsMod/core FILES ${GRAPHICS_MOD_CORE_SRCS})
# The GLSL files of the graphics mod (graphicsMod/**/*.glsl), embedded into the core at build time (core/Glsl.h)
file(GLOB_RECURSE GRAPHICS_MOD_GLSL CONFIGURE_DEPENDS graphicsMod/*.glsl)
source_group(graphicsMod/glsl FILES ${GRAPHICS_MOD_GLSL})
set(GRAPHICS_MOD_GLSL_CPP ${CMAKE_CURRENT_BINARY_DIR}/graphicsModGlsl.cpp)
add_custom_command(OUTPUT ${GRAPHICS_MOD_GLSL_CPP}
    COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_CURRENT_SOURCE_DIR}/graphicsMod -DOUT=${GRAPHICS_MOD_GLSL_CPP}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/graphicsMod/core/EmbedGlsl.cmake
    DEPENDS ${GRAPHICS_MOD_GLSL} ${CMAKE_CURRENT_SOURCE_DIR}/graphicsMod/core/EmbedGlsl.cmake
    COMMENT "Embedding the GLSL files of the graphics mod"
    VERBATIM)
add_library(graphicsModCore STATIC ${GRAPHICS_MOD_CORE_SRCS} ${GRAPHICS_MOD_GLSL} ${GRAPHICS_MOD_GLSL_CPP})
target_include_directories(graphicsModCore PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/graphicsMod/core)
# Development (switch glsl_reload): the GLSL files are read again from this folder, without a new build
target_compile_definitions(graphicsModCore PRIVATE RTTR_GRAPHICS_MOD_GLSL_DIR="${CMAKE_CURRENT_SOURCE_DIR}/graphicsMod")
set_target_properties(graphicsModCore PROPERTIES CXX_EXTENSIONS OFF)
target_compile_features(graphicsModCore PUBLIC cxx_std_17)
target_link_libraries(graphicsModCore PUBLIC glad Boost::filesystem Boost::disable_autolinking)

add_library(s25Main STATIC ${s25Main_SRCS})
target_include_directories(s25Main PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# stb_truetype (single header, third party) for the TrueType fonts of the interface theme (graphicsMod/ui)
target_include_directories(s25Main SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/external/stb)
set_target_properties(s25Main PROPERTIES CXX_EXTENSIONS OFF)
target_compile_features(s25Main PUBLIC cxx_std_17)

target_link_libraries(s25Main PUBLIC
    siedler2
    lobby_c
    s25util::common
    s25util::network
    mygettext
    s25Common
    rttrConfig
    gamedata
    glad
    graphicsModCore
    driver
    Boost::filesystem Boost::disable_autolinking
    PRIVATE BZip2::BZip2 Boost::iostreams Boost::locale Boost::nowide samplerate_cpp
)

if(RTTR_CAPTURE_MODE)
    target_link_libraries(s25Main PRIVATE ZLIB::ZLIB)
endif()
if(RTTR_WORLD_LOOK)
    target_compile_definitions(s25Main PRIVATE RTTR_WORLD_LOOK)
endif()
if(RTTR_WATER_SHADER)
    target_compile_definitions(s25Main PRIVATE RTTR_WATER_SHADER)
endif()
if(RTTR_TERRAIN_SHADER)
    target_compile_definitions(s25Main PRIVATE RTTR_TERRAIN_SHADER)
endif()
if(RTTR_LAVA_SHADER)
    target_compile_definitions(s25Main PRIVATE RTTR_LAVA_SHADER)
endif()
if(RTTR_GROUND_DECORATION)
    target_compile_definitions(s25Main PRIVATE RTTR_GROUND_DECORATION)
endif()
if(RTTR_SOFT_ROADS)
    target_compile_definitions(s25Main PRIVATE RTTR_SOFT_ROADS)
endif()
if(RTTR_HD_ASSETS)
    target_link_libraries(s25Main PRIVATE ZLIB::ZLIB)
    target_compile_definitions(s25Main PRIVATE RTTR_HD_ASSETS)
endif()

if(WIN32 OR CYGWIN)
    include(CheckIncludeFiles)
    check_include_files("windows.h;dbghelp.h" RTTR_BACKTRACE_HAS_DBGHELP)
else()
    set(RTTR_BACKTRACE_HAS_DBGHELP OFF)
endif()
if(NOT WIN32)
    find_package(Backtrace)
    if(Backtrace_FOUND)
        target_include_directories(s25Main SYSTEM PRIVATE ${Backtrace_INCLUDE_DIRS})
        target_link_libraries(s25Main PRIVATE ${Backtrace_LIBRARIES})
    endif()
    set(RTTR_BACKTRACE_HAS_FUNCTION ${Backtrace_FOUND})
endif()
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/backtrace_config.h.cmake backtrace_config.h @ONLY)
# Build number of the graphics mod in the footer of the menus (graphicsMod/ui/UiFooter). A packager sets a number that
# grows with every version of the mod, by default it is the number of commits from RTTR_REVISION to the checkout.
if(NOT DEFINED RTTR_GRAPHICS_MOD_BUILD)
    set(RTTR_GRAPHICS_MOD_BUILD 0)
    find_package(Git QUIET)
    if(GIT_FOUND)
        execute_process(COMMAND ${GIT_EXECUTABLE} rev-list --count ${RTTR_REVISION}..HEAD
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
            OUTPUT_VARIABLE commitCount RESULT_VARIABLE gitResult
            OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        if(gitResult EQUAL 0 AND commitCount MATCHES "^[0-9]+$")
            set(RTTR_GRAPHICS_MOD_BUILD ${commitCount})
        endif()
    endif()
endif()
if(NOT RTTR_GRAPHICS_MOD_BUILD MATCHES "^[0-9]+$")
    message(FATAL_ERROR "RTTR_GRAPHICS_MOD_BUILD must be a number: '${RTTR_GRAPHICS_MOD_BUILD}'")
endif()
include(${CMAKE_CURRENT_SOURCE_DIR}/graphicsMod/ui/UiFooter.cmake)
target_include_directories(s25Main PRIVATE ${CMAKE_CURRENT_BINARY_DIR})

# For clock_gettime etc. this is required on some platforms/compilers
find_library(LIBRT rt)
if(LIBRT)
    target_link_libraries(s25Main PUBLIC ${LIBRT})
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(s25Main PUBLIC ${CMAKE_DL_LIBS}) # For dynamic driver loading (DriverWrapper)
endif()

include(EnableWarnings)
enable_warnings(s25Main)
