// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/roadtraffic/RoadTraffic.h"
#include "gameTypes/Direction.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/MapCoordinates.h"
#include <cstddef>
#include <vector>

class GameWorldBase;
class RoadSegment;

/// The traffic of the chosen goods on the roads of the chain of the goods and roads view as a plan: how much of the
/// time the carriers, donkeys and boats of each road carry one of them over it, smoothed over the game time as the
/// light of the roads by their traffic, as a share of the traffic of the busiest road of the chain. Display only: it
/// reads the carriers of the roads and keeps a cache of the weights by road, nothing of it goes into the game state,
/// savegames, replays or the network.
namespace graphicsMod::farView::wareTraffic {

/// The carriers of the road (its carrier and a donkey or a boat) that carry one of the goods (a shield of any nation
/// for a shield)
unsigned getNumCarrying(const RoadSegment& road, const std::vector<GoodType>& goods);

/// Share of a road whose traffic has the smoothed weight of the traffic of the busiest road of the chain, whose weight
/// is busiest: from 0 to 1, small for all roads while the chain carries next to nothing
float getShare(float weight, float busiest);

/// How well the traffic of goods chosen at game frame chosenGF is known at game frame gf: from 0 just after the choice,
/// when all roads of the chain look alike, to 1 once the smoothing has caught up with it
float getCertainty(unsigned chosenGF, unsigned gf);

/// The smoothed traffic of the chosen goods by road since they were chosen, kept from frame to frame with the chain
/// (blueprint::getWareHistory)
struct History
{
    /// World and goods the weights belong to, game frame of the choice and of the last frame weighed
    const GameWorldBase* world = nullptr;
    std::vector<GoodType> goods;
    unsigned chosenGF = 0;
    unsigned gf = 0;
    roadTraffic::SmoothedWeights weights;
};

/// Where a road of the chain starts: the flag or building at one of its ends and the direction of the road from there
struct RoadStart
{
    MapPoint pt;
    Direction dir;
};

/// The traffic of the chosen goods on the roads of a chain in one frame, by their index in the roads (those of the
/// segments of blueprint::getGoldSegments). Each road is weighed once per frame, into the history: other goods,
/// another world, a jump back in the game time or a long pause of the weighing start it anew.
class FrameShares
{
public:
    FrameShares(const GameWorldBase& world, const std::vector<GoodType>& goods, const std::vector<RoadStart>& roads,
                History& history);
    /// Share of the traffic of the road of that of the busiest one (getShare)
    float getShare(size_t road) const;
    /// How well the traffic is known (getCertainty)
    float getCertainty() const { return certainty_; }

private:
    std::vector<float> shares_;
    float certainty_ = 0.f;
};

} // namespace graphicsMod::farView::wareTraffic
