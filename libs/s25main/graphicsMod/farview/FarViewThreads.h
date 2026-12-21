// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "gameTypes/MapCoordinates.h"
#include <map>
#include <vector>

class GameWorldBase;
namespace graphicsMod::frame {
struct FrameContext;
}

/// The threads of the goods and roads view as a plan (graphicsMod::farView::goods): along the gold roads of the chain
/// (blueprint::getGoldSegments) between the flags of the viewer drawn in the frame, in the workshops view as a plan in
/// copper along the roads of its chain
namespace graphicsMod::farView::goods {

/// The flags of the viewer drawn in a frame and the threads placed from them. The adapter keeps it from frame to frame.
class Threads
{
public:
    /// A new frame of objects starts: the flags of the frame before are gone
    void beginFrame();
    /// A flag of the viewer is drawn at pos (pixels of the world as the objects are drawn): the threads are placed from
    /// it
    void addFlag(MapPoint pt, const PointF& pos);
    /// The points of a way over the nodes in pixels of the world as the objects are drawn, placed from a flag drawn in
    /// the frame at one of its ends, else on it, else from any (so no wrap of the map lies between them where the way
    /// is on the screen); none if no flag is drawn
    std::vector<PointF> placeWay(const GameWorldBase& world, const std::vector<MapPoint>& nodes) const;
    /// The threads along the gold roads of the chain over the map of the far view, in the matrices of the objects:
    /// each runs along the way of a segment from its flag to the next one
    void draw(const frame::FrameContext& context, const GameWorldBase& world) const;

private:
    /// A flag drawn in the frame: its node and where it is drawn
    struct DrawnFlag
    {
        MapPoint pt;
        PointF pos;
    };
    std::map<MapPoint, DrawnFlag, MapPointLess> flags_;
};

} // namespace graphicsMod::farView::goods
