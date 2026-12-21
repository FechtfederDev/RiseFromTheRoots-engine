// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameData/const_gui_ids.h"

/// Ids of the windows of the graphics mod: behind those of all other windows, also of those for each building
/// Developer menu of the graphics mod (iwGraphicsMod)
constexpr auto CGI_GRAPHICS_MOD = static_cast<GUI_ID>(CGI_NEXT);
/// Input line of the developer menu of the graphics mod (iwGraphicsModConsole)
constexpr auto CGI_GRAPHICS_MOD_CONSOLE = static_cast<GUI_ID>(CGI_NEXT + 1);

static_assert(CGI_GRAPHICS_MOD >= CGI_NEXT && CGI_GRAPHICS_MOD_CONSOLE >= CGI_NEXT);
static_assert(CGI_GRAPHICS_MOD != CGI_GRAPHICS_MOD_CONSOLE);
