// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"

class GameWorldBase;
class noBase;
namespace graphicsMod::frame {
struct FrameContext;
}

namespace graphicsMod::farView {

/// An object the world view draws, with its foot at pos: if it is one of the own buildings of the viewer and the far
/// view shows a view that draws for it, the spots of that view go into the overlay of the far view (FarViewOverlay).
/// Reads the game state only, of the buildings of the viewer and nothing of other players (so nothing the fog of war
/// hides).
void observeObject(const frame::FrameContext& context, const GameWorldBase& world, const noBase& object,
                   const DrawPoint& pos);

} // namespace graphicsMod::farView
