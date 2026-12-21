// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include <vector>

namespace graphicsMod::frame {
struct FrameContext;
}

/// The reach of a building the game shows on the map (addon "Show building radius", GameWorldView::drawRadiusOutline):
/// with the new look a closed line in the bronze of the interface theme with a dark halo through the nodes at the
/// edge of the reach, instead of the red squares of the original. Display only: it draws what the view gives it.
namespace graphicsMod::uiRadiusPreview {

/// The nodes at the edge of a reach as a closed line: sorted by their angle round the centre, the first one again at
/// the end. Fewer than three nodes: none.
std::vector<DrawPoint> getRing(const DrawPoint& centre, std::vector<DrawPoint> edge);
/// Draws the ring of the nodes at the edge round the centre (positions as the view draws, after its offset). False
/// without the new look or with the setting radius_preview off: the view draws the original then. The opacity (0 to 1)
/// is that of the whole line, for one that fades.
bool draw(const frame::FrameContext& context, const DrawPoint& centre, const std::vector<DrawPoint>& edge,
          float opacity = 1.f);

/// The game shows the reach of the building under the mouse in every view
/// (GameWorldView::updateRadiusPreviewForMousePos, which the original game does not have): without the new look
/// (newLookOn) or with the setting radius_preview off. Else only the action window shows a reach, of the building to
/// build, and the mod that of an own building the mouse rests on, whatever the addon (farView::reachHover).
bool showsOutlineUnderMouse(bool newLookOn, int setting);
/// The same for the new look and the setting now
bool showsOutlineUnderMouse();

} // namespace graphicsMod::uiRadiusPreview
