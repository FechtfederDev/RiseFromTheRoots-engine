// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/terrain/RoadsLayer.h"
#include "graphicsMod/terrain/MapGame.h"

// The road layer of the terrain hook: the looks of the soft roads (graphicsMod/SoftRoads) per road index and the
// flags visible in this frame, the roads stay on them. The roads themselves are taken in TerrainHook::WaysScope.

namespace graphicsMod {

void RoadsLayer::build()
{
    buildRoads(view_);
}

void RoadsLayer::beginFrame(const frame::FrameContext& context)
{
    // Soft roads: they stay on the flags visible to the player
    roads_ = !roadGroups_.empty() && softRoads::isShown(context);
    roadFlags_.clear();
    roadsAllVisible_ = roads_ && game_.hasViewer() && game_.isAllVisible();
}

void RoadsLayer::addNode(unsigned firstTriangle, const MapPos& posOffset)
{
    const MapView& r = view_;
    const unsigned node = firstTriangle / 2;
    const MapPt pt(static_cast<uint16_t>(node % r.size.x), static_cast<uint16_t>(node / r.size.x));
    if(game_.isFlagShown(pt, roadsAllVisible_))
    {
        // (the same position as the roads from this node: TerrainRenderer::prepareWaysPoint)
        const MapPos pos = MapPos(r.vertexPos(pt)) + posOffset;
        roadFlags_.push_back({{float(pos.x), float(pos.y)}});
    }
}

void RoadsLayer::buildRoads(const MapView& desc)
{
    const MapView& r = view_;
    roadGroups_.assign(r.roads.size(), softRoads::Group{});
    for(unsigned i = 0; i < r.roads.size(); i++)
    {
        if(!r.roads[i].texture)
            continue;
        softRoads::Group& group = roadGroups_[i];
        switch(r.roads[i].type)
        {
            case MapRoadType::Upgraded: group.style = softRoads::Style::Gravel; break;
            case MapRoadType::Mountain: group.style = softRoads::Style::Stone; break;
            default: group.style = softRoads::Style::Earth; break;
        }
        const MapLandscape& ls = desc.get(r.roads[i].landscape);
        group.landscape = ls.s2Id == 1 ? softRoads::Landscape::Wasteland :
                                         ls.isWinter ? softRoads::Landscape::Winter : softRoads::Landscape::Greenland;
        // Colors of the original texture (the part drawn: its size, not the texture size)
        group.palette = softRoads::makePalette(game_.getRoadPixels(i));
    }
}
} // namespace graphicsMod
