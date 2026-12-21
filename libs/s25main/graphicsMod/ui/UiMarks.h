// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "UiTokens.h"

/// Small marks at the right end of a field that tell what a click on it opens
namespace graphicsMod::uiMarks {

/// Colour of the marks: the light bronze of the game lobby
constexpr uiTokens::Rgba COLOR(0xd8, 0xb7, 0x80, 0xff);

/// An angle pointing down (or up), centred at x, y and size wide: the field opens a drop-down list
void drawAngle(float x, float y, float size, uiTokens::Rgba color, bool pointsUp = false);

/// Four small squares, centred at x, y and size wide: the field opens a window with the choices
void drawSquares(float x, float y, float size, uiTokens::Rgba color, float scale);

} // namespace graphicsMod::uiMarks
