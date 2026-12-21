# Copyright (C) 2005 - 2026 Settlers Freaks <sf-team at siedler25.org>
#
# SPDX-License-Identifier: GPL-2.0-or-later

# Writes the time of the build of the graphics mod for the footer of the menus (graphicsMod/ui/UiFooter), run as a
# script at build time whenever a source of the game changed: cmake -DIN=<template> -DOUT=<generated header> -P
# UiFooterBuildTime.cmake
# The time is in seconds since 1970 (UTC), the footer shows it in the local time of the player. SOURCE_DATE_EPOCH
# fixes it for reproducible builds.

if(NOT IN OR NOT OUT)
    message(FATAL_ERROR "UiFooterBuildTime.cmake needs -DIN=<template> and -DOUT=<generated header>")
endif()

string(TIMESTAMP RTTR_GRAPHICS_MOD_BUILD_TIME "%s" UTC)
configure_file("${IN}" "${OUT}" @ONLY)
