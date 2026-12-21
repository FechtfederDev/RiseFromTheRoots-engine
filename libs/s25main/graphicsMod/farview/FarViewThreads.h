// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "gameTypes/MapCoordinates.h"

class GameWorldBase;
namespace graphicsMod::frame {
struct FrameContext;
}

/// The threads of the goods and roads view as a plan (graphicsMod::farView::goods): along the gold roads of the chain
/// (blueprint::getGoldSegments) between the flags of the viewer drawn in the frame
namespace graphicsMod::farView::goods {

/// A new frame of objects starts: the flags of the frame before are gone
void beginFrame();
/// A flag of the viewer is drawn at pos (pixels of the world as the objects are drawn): kept if it is on the gold
/// roads of the chain
void addFlag(MapPoint pt, const PointF& pos);
/// The threads along the gold roads of the chain over the map of the far view, in the matrices of the objects: each
/// runs along the way of a segment from its flag to the next one
void drawThreads(const frame::FrameContext& context, const GameWorldBase& world);

} // namespace graphicsMod::farView::goods
