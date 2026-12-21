// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Rect.h"
#include <string>

/// The place of the windows of the views of the far view (goods, transport and distribution, military, workshops):
/// all of them float at the left edge of the game screen, the first in the middle of the height, a second one beside
/// it at its right with the tops in one line. They keep clear of the switch of the views at the top and of the edges
/// of the screen, so the bar of the game at the bottom in the middle and the windows of the game keep their places.
/// Display only.
namespace graphicsMod::farView::panels {

/// At least between a window and each edge of the screen: the border of the game screen (12 pixels) and 16 free of
/// it, so the window floats
constexpr int SCREEN_MARGIN = 28;
/// Free space between two windows side by side
constexpr int GAP = 8;

/// The frame of a window of the size at the left edge of the screen, in the middle of its height
Rect getFrame(const Extent& screenSize, const Extent& size);
/// The frame of a window of the size at the right of the window at frame, its top in line with that one where the
/// switch of the views and the bottom edge of the screen leave the room
Rect getFrameBeside(const Extent& screenSize, const Rect& frame, const Extent& size);

/// The text of a control drawn as a picture in a small window beside the mouse, as the tooltips of the game
void drawTooltip(const std::string& text);

} // namespace graphicsMod::farView::panels
