// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/MapCoordinates.h"
#include <optional>
#include <vector>

class GameWorldBase;
class GameWorldViewer;
class GamePlayer;
class nobUsual;
namespace graphicsMod::frame {
struct FrameContext;
}

/// The chain of a type of workshop chosen in the workshops view as a plan: a click on an own workshop chooses its type,
/// and from all own workshops of the type the roads to their nearest suppliers and to their nearest consumers light up
/// with a pulse running along them the way the goods go, in bronze to them and in patina from them, as many links back
/// and on as set. Display only: reads the buildings, stores and roads of the viewer.
namespace graphicsMod::farView::workshopChain {

/// The values of the settings in their units
struct Params
{
    float opacity;          ///< "far_view_workshop_chain_percent" as a share, 0 no chain
    float pulse;            ///< "far_view_workshop_chain_pulse_percent" as a share, 0 the roads only
    float period;           ///< "far_view_workshop_chain_period_s": seconds from one pulse to the next
    unsigned supplyLinks;   ///< "far_view_workshop_chain_supply_links": links back to the suppliers
    unsigned consumerLinks; ///< "far_view_workshop_chain_consumer_links": links on to the consumers
};
Params getParams();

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
/// The links of all own workshops of the type, and from their partners that are workshops the links on away from them,
/// up to supplyLinks links back and consumerLinks links on (each partner followed once, at most maxLinks links, the
/// nearer links first)
std::vector<Link> getChainLinks(const GameWorldBase& world, const GamePlayer& player, BuildingType type,
                                unsigned supplyLinks, unsigned consumerLinks, size_t maxConsumers, size_t maxLinks);

/// A click of the viewer on the node pt of the map: in the workshops view as a plan it chooses the type of the own
/// workshop there and forgets the one before if there is none (the click goes on to the game as before)
void choose(const GameWorldViewer& viewer, MapPoint pt);
/// The type of workshop chosen, none if none is
std::optional<BuildingType> getChosen();
/// Forgets the chosen type
void forget();

/// The frame starts: no building drawn yet
void beginFrame();
/// A building of the viewer at pt is drawn at pos (pixels of the world as the objects are drawn): the chain is placed
/// from it
void addDrawn(MapPoint pt, const PointF& pos);
/// The roads of the chain with their pulses over the map of the far view, in the matrices of the objects
void draw(const frame::FrameContext& context);

} // namespace graphicsMod::farView::workshopChain
