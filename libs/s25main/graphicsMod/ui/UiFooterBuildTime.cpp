// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiFooter.h"
#include "graphicsModBuildTime.h"

namespace graphicsMod::uiFooter {

// In a file of its own: only this one compiles again when the time of the build changes
s25util::time64_t getBuildTime()
{
    return build::TIME;
}

} // namespace graphicsMod::uiFooter
