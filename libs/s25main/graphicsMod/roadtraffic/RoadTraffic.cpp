// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/roadtraffic/RoadTraffic.h"
#include "EventManager.h"
#include "RoadSegment.h"
#include "enum_cast.hpp"
#include "figures/nofCarrier.h"
#include "graphicsMod/Register.h"
#include "helpers/EnumRange.h"
#include "helpers/MaxEnumValue.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "nodeObjs/noFlag.h"
#include "nodeObjs/noRoadNode.h"
#include "gameTypes/Direction.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace graphicsMod::roadTraffic {

namespace {
    /// Shares of the weight: the productivity of the busier carrier counts most, a donkey on the road and the wares
    /// waiting for it lift it, a road with a donkey that carries all the time and a full flag is far over 1
    constexpr float PRODUCTIVITY_SHARE = 0.75f;
    constexpr float DONKEY_SHARE = 0.25f;
    constexpr float WARES_SHARE = 0.25f;
    /// Wares waiting for a road from which they lift its weight fully (a flag holds up to 8)
    constexpr unsigned WARES_FULL = 6;
    /// Productivity of a carrier in percent (nofCarrier::getProductivity) at which it always carries
    constexpr float FULL_PRODUCTIVITY = 100.f;
    /// Shares of the light of the quiet and of the busiest roads per stage of map_look_traffic: stage 0 lights all
    /// roads alike, the higher ones leave the quiet roads a fainter light (never none) and let the busiest shine
    /// brighter than the stage of map_look_roads, about as the next one or two stages; a road of middling traffic
    /// stays a little below it
    struct StageShares
    {
        float quiet, busy;
    };
    constexpr std::array<StageShares, MAX_STAGE + 1> STAGE_SHARES = {
      StageShares{.quiet = 1.f, .busy = 1.f}, StageShares{.quiet = 0.6f, .busy = 1.3f},
      StageShares{.quiet = 0.3f, .busy = 1.8f}, StageShares{.quiet = 0.15f, .busy = MAX_LIGHT_SHARE}};
    /// Time constant of the smoothing in game frames: 200 frames are 10 s at the normal speed of the game, the light
    /// of a road follows a change of its traffic within about half a minute
    constexpr float TIME_CONSTANT_GF = 200.f;
    /// Roads not updated for this many game frames are forgotten, checked every FORGET_INTERVAL_GF game frames
    constexpr unsigned FORGET_AFTER_GF = 6000;
    constexpr unsigned FORGET_INTERVAL_GF = 1000;
    /// Pieces a road has at most: following a road further stops (the world is not consistent there)
    constexpr unsigned MAX_ROAD_PIECES = 1024;
    /// Directions a node owns the roads of (the others are those of its neighbours)
    constexpr unsigned NUM_ROAD_DIRS = helpers::NumEnumValues_v<RoadDir>;

    struct State
    {
        /// World the weights belong to, game frame of their last update and of the last check for old roads
        const GameWorldBase* world = nullptr;
        unsigned gf = 0;
        unsigned forgottenGF = 0;
        SmoothedWeights weights;
        /// Weight of each piece of road weighed in this frame, by the index of its node and its direction
        std::unordered_map<unsigned, float> pieceWeights;
    };

    State& state()
    {
        static State s;
        return s;
    }

    /// Key of the piece of road from pt in dir, the same as from its other end in the opposite direction
    unsigned pieceKey(const GameWorldBase& world, const MapPoint pt, const Direction dir)
    {
        // The three directions East, SouthEast, SouthWest are the road directions of a node, the others those of its
        // neighbour back to it
        const unsigned dirIdx = rttr::enumCast(dir);
        if(dirIdx >= NUM_ROAD_DIRS)
            return (world.getIdx(pt) * NUM_ROAD_DIRS) + (dirIdx - NUM_ROAD_DIRS);
        return (world.getIdx(world.getNeighbour(pt, dir)) * NUM_ROAD_DIRS) + dirIdx;
    }

    /// The direction of the road at pt other than back, if there is one
    std::optional<Direction> findOtherRoad(const GameWorldBase& world, const MapPoint pt, const Direction back)
    {
        for(const Direction dir : helpers::EnumRange<Direction>{})
        {
            if(dir != back && world.getPointRoad(pt, dir) != PointRoad::None)
                return dir;
        }
        return std::nullopt;
    }
} // namespace

// The stages of the setting are those of the shares
static_assert(static_cast<int>(MAX_STAGE) == reg::entry(reg::Key::map_look_traffic).maxValue);

float getWeight(const RoadLoad& load)
{
    const float wares = std::min(static_cast<float>(load.numWaresWaiting) / WARES_FULL, 1.f);
    const float weight = (PRODUCTIVITY_SHARE * std::clamp(load.carrierProductivity, 0.f, 1.f))
                         + (load.isDonkeyRoad ? DONKEY_SHARE : 0.f) + (WARES_SHARE * wares);
    return std::min(weight, 1.f);
}

float getLightShare(const unsigned stage, const float weight)
{
    const StageShares& shares = STAGE_SHARES[std::min(stage, MAX_STAGE)];
    return shares.quiet + ((shares.busy - shares.quiet) * std::clamp(weight, 0.f, 1.f));
}

float getLightScale(const unsigned stage)
{
    return stage == 0 ? 1.f : MAX_LIGHT_SHARE;
}

float SmoothedWeights::update(const unsigned roadId, const float target, const unsigned gf)
{
    const auto [it, isNew] = entries_.try_emplace(roadId, Entry{target, gf});
    Entry& entry = it->second;
    if(isNew || gf < entry.gf)
    {
        entry = Entry{target, gf};
        return target;
    }
    if(gf > entry.gf)
    {
        const float kept = std::exp(-static_cast<float>(gf - entry.gf) / TIME_CONSTANT_GF);
        entry = Entry{target + ((entry.weight - target) * kept), gf};
    }
    return entry.weight;
}

void SmoothedWeights::forgetOld(const unsigned gf)
{
    for(auto it = entries_.begin(); it != entries_.end();)
    {
        if(it->second.gf + FORGET_AFTER_GF < gf)
            it = entries_.erase(it);
        else
            ++it;
    }
}

const RoadSegment* findRoad(const GameWorldBase& world, const MapPoint pt, const RoadDir dir)
{
    MapPoint cur = pt;
    Direction next = toDirection(dir);
    if(const auto* node = world.getSpecObj<noRoadNode>(cur))
        return node->getRoute(next);
    // In the middle of a road: along it to its next flag or building, whose route back is the road
    for(unsigned piece = 0; piece < MAX_ROAD_PIECES; piece++)
    {
        cur = world.getNeighbour(cur, next);
        const Direction back = next + 3u;
        if(const auto* node = world.getSpecObj<noRoadNode>(cur))
            return node->getRoute(back);
        const std::optional<Direction> other = findOtherRoad(world, cur, back);
        if(!other)
            return nullptr;
        next = *other;
    }
    return nullptr;
}

RoadLoad getLoad(const GameWorldViewer& gwv, const RoadSegment& road)
{
    RoadLoad load;
    load.isDonkeyRoad = road.getRoadType() == RoadType::Donkey;
    for(unsigned char i = 0; i < 2; i++)
    {
        if(const nofCarrier* carrier = road.getCarrier(i))
        {
            load.carrierProductivity =
              std::max(load.carrierProductivity, static_cast<float>(carrier->getProductivity()) / FULL_PRODUCTIVITY);
        }
    }
    const auto addWares = [&](const noRoadNode* node, const Direction dir) {
        const auto* flag = dynamic_cast<const noFlag*>(node);
        if(flag && gwv.getVisibility(flag->getPos()) == Visibility::Visible)
            load.numWaresWaiting += flag->getNumWaresForRoad(dir);
    };
    addWares(road.getF1(), road.getDir(false, 0));
    addWares(road.getF2(), road.getDir(true, 0));
    return load;
}

FrameLights::FrameLights(const GameWorldViewer& gwv)
    : gwv_(gwv), stage_(static_cast<unsigned>(reg::value(reg::Key::map_look_traffic))),
      gf_(gwv.getWorld().getEvMgr().getCurrentGF())
{
    State& s = state();
    s.pieceWeights.clear();
    const GameWorldBase& world = gwv.getWorld();
    if(s.world != &world || gf_ < s.gf)
    {
        s.weights.clear();
        s.world = &world;
        s.forgottenGF = gf_;
    }
    s.gf = gf_;
    if(gf_ >= s.forgottenGF + FORGET_INTERVAL_GF)
    {
        s.weights.forgetOld(gf_);
        s.forgottenGF = gf_;
    }
}

float FrameLights::getShare(const MapPoint pt, const RoadDir dir)
{
    if(stage_ == 0)
        return 1.f;
    return getLightShare(stage_, getWeight(pt, dir));
}

float FrameLights::getWeight(const MapPoint pt, const RoadDir dir)
{
    // Pieces in the fog of war show the road as last seen: nothing of its traffic now
    if(gwv_.getVisibility(pt) != Visibility::Visible)
        return 0.f;
    State& s = state();
    const GameWorldBase& world = gwv_.getWorld();
    const unsigned key = pieceKey(world, pt, toDirection(dir));
    if(const auto it = s.pieceWeights.find(key); it != s.pieceWeights.end())
        return it->second;
    const RoadSegment* road = findRoad(world, pt, dir);
    if(!road)
        return s.pieceWeights[key] = 0.f;
    const float weight = s.weights.update(road->getObjId(), roadTraffic::getWeight(getLoad(gwv_, *road)), gf_);
    // All pieces of the road get its weight
    MapPoint cur = road->getF1()->getPos();
    for(unsigned i = 0; i < road->getLength(); i++)
    {
        const Direction step = road->getRoute(i);
        s.pieceWeights[pieceKey(world, cur, step)] = weight;
        cur = world.getNeighbour(cur, step);
    }
    s.pieceWeights[key] = weight;
    return weight;
}

} // namespace graphicsMod::roadTraffic
