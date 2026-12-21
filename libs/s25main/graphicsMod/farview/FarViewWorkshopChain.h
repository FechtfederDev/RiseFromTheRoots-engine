// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/MapCoordinates.h"
#include <map>
#include <set>
#include <utility>
#include <vector>

class GameWorldBase;
class GameWorldViewer;
class GamePlayer;
class nobUsual;
class RoadSegment;
namespace graphicsMod::frame {
struct FrameContext;
}
namespace graphicsMod::farView::goods {
class Threads;
}

/// The chain of the types of workshops chosen in the window of the workshops view as a plan: from all own workshops of
/// the types the roads to their nearest suppliers and to their nearest consumers light up as the gold roads of the
/// goods and roads view do (blueprint::setChainRoads), in copper, with lights gliding along them the way the goods go,
/// as many links back and on as set. The buildings of the chain keep their colours. Display only: reads the buildings,
/// stores and roads of the viewer.
namespace graphicsMod::farView::workshopChain {

/// The values of the settings in their units
struct Params
{
    float opacity;          ///< "far_view_workshop_chain_percent" as a share, 0 no chain
    float pulse;            ///< "far_view_workshop_chain_pulse_percent" as a share, 0 the roads only
    float period;           ///< "far_view_workshop_chain_period_s": seconds from one light to the next
    unsigned supplyLinks;   ///< "far_view_workshop_chain_supply_links": links back to the suppliers
    unsigned consumerLinks; ///< "far_view_workshop_chain_consumer_links": links on to the consumers
};
Params getParams();

/// The types whose chain the view shows: the workshops chosen in its window, none without a chain
std::vector<BuildingType> getChainTypes();

/// The goods a type of building needs (it consumes them in the chain of the goods and roads view)
std::vector<GoodType> getInputs(BuildingType type);
/// The goods a type of building makes
std::vector<GoodType> getOutputs(BuildingType type);
/// The types of buildings that make the good (no stores)
std::vector<BuildingType> getProducers(GoodType good);
/// The types of buildings that need the good straight on (no stores)
std::vector<BuildingType> getConsumers(GoodType good);

/// The way of a good between a workshop and one of its partners: the nodes from the building it leaves over the roads
/// to the building it goes to
struct Link
{
    bool isSupply; ///< to the workshop, else from it
    GoodType good;
    std::vector<MapPoint> nodes;
    /// Links between it and the workshops of the chosen type: 1 for their own partners
    unsigned stage = 1;
};
/// The links of the workshop: for each good it needs the nearest own workshop making it over the roads (else the
/// nearest store holding it), for each good it makes the nearest own workshop of each type needing it (else the nearest
/// store), at most maxConsumers of those, the nearest first
std::vector<Link> getLinks(const GameWorldBase& world, const GamePlayer& player, const nobUsual& building,
                           size_t maxConsumers);
/// The links of all own workshops of the types, and from their partners that are workshops the links on away from them,
/// up to supplyLinks links back and consumerLinks links on (each partner followed once, at most maxLinks links each
/// way, the nearer links first)
std::vector<Link> getChainLinks(const GameWorldBase& world, const GamePlayer& player,
                                const std::vector<BuildingType>& types, unsigned supplyLinks, unsigned consumerLinks,
                                size_t maxConsumers, size_t maxLinks);
/// The roads the links run over with the share of the light of each, the largest of the links over it: the share of
/// a link by its stage (goods::getLinkShare), as the gold roads of the goods and roads view
std::map<const RoadSegment*, float> getRoads(const GameWorldBase& world, const std::vector<Link>& links);

/// The links of the chain shown, kept from frame to frame. The adapter keeps it.
class Chain
{
public:
    /// The frame of the viewer starts, before the terrain draws its roads: finds the links of the chain again once a
    /// second of the game or when the choice changed, and lays its roads (blueprint::setChainRoads)
    void update(const GameWorldViewer& viewer);
    /// The building at pt is a partner in the chain shown: it keeps its colours as the workshops of the chosen types
    bool isPartner(MapPoint pt) const;
    /// The lights gliding along the roads of the chain over the map of the far view, in the matrices of the objects,
    /// placed from the flags of the frame
    void draw(const frame::FrameContext& context, const goods::Threads& threads) const;

private:
    /// The links found last, for the world, the player, the game frame period, the types and the links set
    const GameWorldBase* world_ = nullptr;
    unsigned player_ = 0;
    unsigned period_ = 0;
    std::vector<BuildingType> types_;
    std::pair<unsigned, unsigned> numLinks_;
    std::vector<Link> links_;
    /// The nodes of the partners of the links
    std::set<MapPoint, MapPointLess> partners_;
};

} // namespace graphicsMod::farView::workshopChain
