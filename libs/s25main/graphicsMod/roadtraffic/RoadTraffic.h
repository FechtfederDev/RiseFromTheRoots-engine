// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameTypes/MapCoordinates.h"
#include "gameTypes/MapTypes.h"
#include <cstddef>
#include <unordered_map>

class GameWorldBase;
class GameWorldViewer;
class RoadSegment;

/// Traffic of the roads for their light in the map look of the far view (graphics mod): busy roads shine brighter than
/// the stage of the setting "map_look_roads", quiet ones keep a faint light, so the network shows where the wares go.
/// The weight of a road follows the productivity of its busier carrier, a donkey and the wares waiting for it at its
/// flags, smoothed over the game time, so the light changes slowly and never flickers.
///
/// Display only: it reads the world and keeps a cache of the weights by road, nothing of it goes into the game state,
/// savegames, replays or the network. Only roads the viewer sees count, pieces in the fog of war get the faint light,
/// and wares count only at flags the viewer sees. With the setting "map_look_traffic" at 0 every piece gets the full
/// light, as without this module.
namespace graphicsMod::roadTraffic {

/// Highest stage of the setting map_look_traffic (difference between busy and quiet roads)
constexpr unsigned MAX_STAGE = 3;
/// Largest share of the light of the roads a piece gets (the busiest roads at the highest stage)
constexpr float MAX_LIGHT_SHARE = 2.1f;
/// Time constant of the smoothing of the weights in game frames: 200 frames are 10 s at the normal speed of the game,
/// the light of a road follows a change of its traffic within about half a minute
constexpr float TIME_CONSTANT_GF = 200.f;

/// What a road carries at a moment
struct RoadLoad
{
    /// Productivity of its busier carrier from 0 (idle) to 1 (always carrying)
    float carrierProductivity = 0.f;
    bool isDonkeyRoad = false;
    /// Wares waiting at its flags to be carried over it
    unsigned numWaresWaiting = 0;
};

/// Weight of the traffic of a road from 0 (quiet) to 1 (busy)
float getWeight(const RoadLoad& load);
/// Share of the light of the roads a piece of a road with this weight gets at a stage of map_look_traffic: 1 at
/// stage 0, else from the share of the quiet roads at that stage (weight 0) up to that of the busiest (weight 1),
/// at most MAX_LIGHT_SHARE
float getLightShare(unsigned stage, float weight);
/// Largest share of the light at a stage of map_look_traffic: 1 at stage 0, else MAX_LIGHT_SHARE
float getLightScale(unsigned stage);

/// Weights of the roads smoothed over the game time, by the id of the road
class SmoothedWeights
{
public:
    /// Weight of the road at game frame gf, moved from its last weight towards target. A road seen the first time or
    /// after the game time went back starts at target.
    float update(unsigned roadId, float target, unsigned gf);
    /// Forgets the roads not updated for a long time before game frame gf (removed, or long out of sight)
    void forgetOld(unsigned gf);
    /// The road has a weight
    bool hasRoad(unsigned roadId) const { return entries_.count(roadId) > 0; }
    size_t size() const { return entries_.size(); }
    void clear() { entries_.clear(); }

private:
    struct Entry
    {
        float weight;
        unsigned gf;
    };
    std::unordered_map<unsigned, Entry> entries_;
};

/// The road the piece from pt in direction dir belongs to (following it to a flag or building), nullptr if none
const RoadSegment* findRoad(const GameWorldBase& world, MapPoint pt, RoadDir dir);
/// What the road carries now as the viewer sees it: wares count only at flags it sees
RoadLoad getLoad(const GameWorldViewer& gwv, const RoadSegment& road);

/// Light of the pieces of road of one frame by the traffic of their roads. Each road is weighed once per frame.
class FrameLights
{
public:
    explicit FrameLights(const GameWorldViewer& gwv);
    /// Share of the light of the roads for the piece from pt in direction dir (1 while map_look_traffic is 0)
    float getShare(MapPoint pt, RoadDir dir);
    /// Weight of the traffic of the road of the piece from pt in direction dir smoothed over the game time, from 0
    /// (quiet, in the fog of war or no road) to 1 (busy), whatever the stage of map_look_traffic
    float getWeight(MapPoint pt, RoadDir dir);

private:
    const GameWorldViewer& gwv_;
    unsigned stage_;
    unsigned gf_;
};

} // namespace graphicsMod::roadTraffic
