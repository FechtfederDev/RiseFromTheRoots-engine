// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

/// The zoom indicator in the style of the new menus (graphics mod): a small magnifying glass of the interface theme
/// with the zoom factor (0.5 to 3.0) inside, instead of the bitmap magnifier of RttR with a percentage. It sits on the
/// same line at the top of the game screen as the switch of the views of the far view (farView::switcher), so both
/// are tuned to each other.
///
/// Display only: nothing of the game state, the zoom itself is not touched. Only while the interface theme is active
/// (new look with the theme and its fonts), otherwise draw returns nothing and the original indicator is drawn.
namespace graphicsMod::zoomLens {

/// Centre line of the top band of the game screen in units of the interface, shared with the switch of the views
constexpr float BAND_Y = 30.f;

/// The factor as the lens shows it: one decimal, two where a level needs them (1.25), no percent
std::string formatFactor(float zoom);

/// Draws the lens with its right edge at rightEdge (units of the interface) on the band. Returns the width it took
/// including the gap to the next icon, nothing (and nothing drawn) while the theme is not active.
/// dskGameInterface::msgPaintAfter
bool draw(float rightEdge, float zoom, float& width);

} // namespace graphicsMod::zoomLens
