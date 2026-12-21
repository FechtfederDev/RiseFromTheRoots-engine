// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameTypes/BuildingType.h"
#include "gameTypes/MapCoordinates.h"
#include "gameTypes/MapTypes.h"
#include <utility>
#include <vector>

class GameWorldViewer;
namespace graphicsMod::farView::goods {
struct ChainPlace;
}

namespace graphicsMod::farView::blueprint {

/// The goods whose buildings the blueprint view highlights (register far_view_blueprint_group)
enum class Group : unsigned
{
    Wood,
    Stone,
    Food,
    Metal,
    Military
};
constexpr unsigned NUM_GROUPS = 5;

/// The group chosen in the register, the first one for a value out of range
Group getGroup();

/// A building of this type belongs to the group (military buildings are not of the types of the register of usual
/// buildings: they belong to the group Military as a whole)
bool isInGroup(Group group, BuildingType type);

/// The building is highlighted: it belongs to the viewer (owner and viewer are player numbers) and to the group. What
/// others own is never highlighted.
bool isHighlighted(unsigned viewerId, unsigned ownerId, Group group, BuildingType type);

/// The values of the settings in their units
struct Params
{
    float opacity;        ///< "far_view_blueprint_opacity_percent" as a share
    float outline;        ///< "far_view_blueprint_outline_percent" as a share
    float outlineWidthPx; ///< "far_view_blueprint_outline_px"
    float glow;           ///< "far_view_blueprint_glow_percent" as a share
    /// "far_view_blueprint_highlight_outline": the highlighted buildings have the outlines
    bool hasHighlightOutline;
};
Params getParams();

/// The colour the highlighted buildings shimmer in and are outlined with
enum class Accent
{
    Gold,  ///< the blueprint view and the goods and roads view, as their gold roads
    Copper ///< the workshops view as a plan
};
Accent getAccent();

/// The edges of the roads of the viewer that lie on the shortest ways between the flags of its highlighted
/// buildings (of the group, or of the chain of the goods and roads view as a plan), found again once a second of the
/// game
class GoldRoads
{
public:
    explicit GoldRoads(const GameWorldViewer& viewer);
    /// The plan look is on: its roads have a share of the gold only, no light of the traffic
    bool isActive() const { return isActive_; }
    /// 1 for an edge of a road from pt in direction dir that is gold, else 0
    float getShare(MapPoint pt, RoadDir dir) const;

private:
    bool isActive_ = false;
    /// The view has gold roads (those of the workshops view stay plain)
    bool hasGold_ = false;
    unsigned width_ = 0;
};

/// A segment of the gold roads: the nodes of its way from the flag at one end to the flag at the other, and its share
/// of the gold (1 in full)
struct GoldSegment
{
    std::vector<MapPoint> nodes;
    float share;
};
/// The pieces of the threads along a segment: one between each two nodes of its way that follow each other, so a
/// thread runs along the road from one flag to the next and never across to a flag farther off
std::vector<std::pair<MapPoint, MapPoint>> getThreadPieces(const GoldSegment& segment);
/// The segments of the gold roads of the last search (GoldRoads)
const std::vector<GoldSegment>& getGoldSegments();
/// The place of a type of building in the chain of the goods and roads view of the last search (GoldRoads)
const goods::ChainPlace& getChainPlace(BuildingType type);

/// Sets the uniforms of the blueprint look in the colour program (bound)
void upload(unsigned program);

} // namespace graphicsMod::farView::blueprint
