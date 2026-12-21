// Copyright (C) 2005 - 2026 Settlers Freaks <sf-team at siedler25.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "s25util/MyTime.h"

namespace graphicsMod::uiFooter::build {
/// Time of the build of the graphics mod in seconds since 1970 (UTC), written by UiFooterBuildTime.cmake
constexpr s25util::time64_t TIME = @RTTR_GRAPHICS_MOD_BUILD_TIME@;
} // namespace graphicsMod::uiFooter::build
