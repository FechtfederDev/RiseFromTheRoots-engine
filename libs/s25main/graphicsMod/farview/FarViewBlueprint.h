// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameTypes/BuildingType.h"
#include "gameTypes/Direction.h"
#include "gameTypes/MapCoordinates.h"
#include "gameTypes/MapTypes.h"
#include <map>
#include <optional>
#include <set>
#include <utility>
#include <vector>

class GameWorldBase;
class GameWorldViewer;
class noFlag;
class RoadSegment;
namespace graphicsMod::farView::goods {
struct ChainPlace;
}
namespace graphicsMod::farView::wareTraffic {
struct History;
}

namespace graphicsMod::farView::blueprint {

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
    Gold,  ///< the goods and roads view, as its gold roads
    Copper ///< the workshops view as a plan
};
Accent getAccent();

/// The edges of the roads of the viewer that lie on the shortest ways between the flags of the links of the chain of
/// the goods and roads view as a plan, found again once a second of the game, or in the workshops view as a plan those
/// of its chain (setChainRoads), lit the same way in copper
class GoldRoads
{
public:
    explicit GoldRoads(const GameWorldViewer& viewer);
    /// The plan look is on: its roads have a share of the gold only, no light of the traffic
    bool isActive() const { return isActive_; }
    /// 1 for an edge of a road from pt in direction dir that is gold, else 0
    float getShare(MapPoint pt, RoadDir dir) const;
    /// No good is chosen: the gold roads are the whole network of the viewer
    bool isNetwork() const { return isNetwork_; }
    /// The gold roads are those of the chain of the chosen goods
    bool isGoodsChain() const { return hasGold_ && !isChain_ && !isNetwork_; }
    /// The index in getGoldSegments of the segment of the gold edge of a road from pt in direction dir, none if it is
    /// not gold
    std::optional<size_t> getSegment(MapPoint pt, RoadDir dir) const;

    /// An edge of the gold roads: its share of the gold and the index of its segment in getGoldSegments
    struct Edge
    {
        float share;
        size_t segment;
    };

private:
    const Edge* findEdge(MapPoint pt, RoadDir dir) const;

    bool isActive_ = false;
    bool isNetwork_ = false;
    /// The view has gold roads (those of the workshops view only with a chain)
    bool hasGold_ = false;
    /// The roads are those of the chain of the workshops view
    bool isChain_ = false;
    unsigned width_ = 0;
};

/// A segment of the gold roads: the nodes of its way from the flag at one end to the flag at the other, the direction
/// of the road from the first one and its share of the gold (1 in full)
struct GoldSegment
{
    std::vector<MapPoint> nodes;
    Direction start;
    float share;
};
/// The segments of the gold roads of the last search (GoldRoads), in the workshops view those of its chain
const std::vector<GoldSegment>& getGoldSegments();
/// The roads of the chain of the workshops view with their shares of the light (1 in full), laid before the terrain
/// draws its roads; none: the view shows no chain
void setChainRoads(const GameWorldBase& world, const std::map<const RoadSegment*, float>& segments);
/// The shortest way over the roads to a flag: the flag before it on the way, the segment of road from that one to it
/// and the length of the way
struct Way
{
    const noFlag* previous = nullptr;
    const RoadSegment* segment = nullptr;
    unsigned length = 0;
};
/// The shortest ways from a flag over the roads to all flags it reaches (not into a building at the end of a road)
std::map<const noFlag*, Way> getWays(const noFlag& source);
/// The roads of the player, those to its buildings too: the whole network, gold while the goods and roads view shows
/// no good
std::set<const RoadSegment*> getNetwork(const GameWorldBase& world, unsigned playerId);
/// The place of a type of building in the chain of the goods and roads view of the last search (GoldRoads)
const goods::ChainPlace& getChainPlace(BuildingType type);
/// The traffic of the chosen goods on the roads of the chain of the goods and roads view, kept with the chain
wareTraffic::History& getWareHistory();

/// Sets the uniforms of the blueprint look in the colour program (bound)
void upload(unsigned program);

} // namespace graphicsMod::farView::blueprint
