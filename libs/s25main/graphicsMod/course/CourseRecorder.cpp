// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/course/CourseRecorder.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "RttrForeachPt.h"
#include "buildings/noBaseBuilding.h"
#include "helpers/EnumRange.h"
#include "notifications/BuildingNote.h"
#include "notifications/NodeNote.h"
#include "world/GameWorldBase.h"
#include "gameTypes/JobTypes.h"
#include <algorithm>
#include <iterator>
#include <utility>

namespace graphicsMod::gameCourse {

namespace {
    /// Changes within this time (5 s at normal speed) become one step
    constexpr unsigned STEP_LENGTH_GF = 100;

    uint32_t getNodeIndex(const MapExtent& size, const MapPoint pt)
    {
        return static_cast<uint32_t>(pt.y) * size.x + pt.x;
    }

    /// Index of the player + 1 of the finished building at the node, 0 without one
    uint8_t getBuildingOwner(const GameWorldBase& world, const MapPoint pt)
    {
        const noBase* object = world.getNO(pt);
        if(!object || object->getType() != NodalObjectType::Building)
            return 0;
        return static_cast<const noBaseBuilding&>(*object).getPlayer() + 1;
    }

    /// The last change of each node, ascending, without those that lead to the owner in state; state follows them
    std::vector<NodeChange> applyChanges(std::vector<NodeChange> changes, std::vector<uint8_t>& state)
    {
        std::stable_sort(changes.begin(), changes.end(),
                         [](const NodeChange& lhs, const NodeChange& rhs) { return lhs.node < rhs.node; });
        std::vector<NodeChange> result;
        for(auto it = changes.begin(); it != changes.end(); ++it)
        {
            const auto next = std::next(it);
            const bool isLast = next == changes.end() || next->node != it->node;
            if(!isLast || state[it->node] == it->owner)
                continue;
            state[it->node] = it->owner;
            result.push_back(*it);
        }
        return result;
    }

    /// The goods the statistics of the game still know about: the sums of its long steps and what is left over in the
    /// short ones. Up to the 16 hours they reach back, and rounded where the game sums up its steps.
    std::array<unsigned, NUM_STAT_MERCHANDISE_TYPES> estimateGoods(const GamePlayer& player)
    {
        std::array<unsigned, NUM_STAT_MERCHANDISE_TYPES> goods{};
        for(const auto time : helpers::enumRange<StatisticTime>())
        {
            const GamePlayer::Statistic& statistic = player.getStatistic(time);
            unsigned index = statistic.currentIndex;
            for(unsigned i = std::min<unsigned>(statistic.counter, NUM_STAT_STEPS); i > 0; --i)
            {
                for(unsigned good = 0; good < goods.size(); ++good)
                    goods[good] += statistic.merchandiseData[good][index];
                index = (index + NUM_STAT_STEPS - 1) % NUM_STAT_STEPS;
            }
        }
        return goods;
    }
} // namespace

Recorder::Recorder(const GameWorldBase& world) : world_(world)
{
    course_.mapSize = world.getSize();
    course_.counts.resize(world.getNumPlayers());
    land_.assign(course_.getNumNodes(), 0);
    buildings_.assign(course_.getNumNodes(), 0);
    open_.gf = getGF();
    RTTR_FOREACH_PT(MapPoint, world.getSize())
    {
        const uint32_t node = getNodeIndex(world.getSize(), pt);
        if(const uint8_t owner = world.getNode(pt).owner)
            open_.land.push_back({node, owner});
        if(const uint8_t owner = getBuildingOwner(world, pt))
            open_.buildings.push_back({node, owner});
    }
    closeStep();
    for(unsigned i = 0; i < world.getNumPlayers(); ++i)
    {
        const GamePlayer& player = world.getPlayer(i);
        numSoldiers_.push_back(countSoldiers(i));
        goodsIndex_.push_back(player.getStatistic(StatisticTime::T15Minutes).currentIndex);
        course_.counts[i].goods = estimateGoods(player);
    }
    NotificationManager& notifications = world.getNotifications();
    nodeSubscription_ = notifications.subscribe<NodeNote>([this](const NodeNote& note) { onNote(note); });
    buildingSubscription_ = notifications.subscribe<BuildingNote>([this](const BuildingNote& note) { onNote(note); });
}

unsigned Recorder::getGF() const
{
    return world_.getEvMgr().getCurrentGF();
}

unsigned Recorder::countSoldiers(const unsigned player) const
{
    const Inventory& inventory = world_.getPlayer(player).getInventory();
    unsigned number = 0;
    for(const Job job : SOLDIER_JOBS)
        number += inventory[job];
    return number;
}

void Recorder::countGoods(const unsigned player)
{
    // The game closes a step of its statistics every 30 seconds, the goods of the one it is at are not known yet
    const GamePlayer::Statistic& statistic = world_.getPlayer(player).getStatistic(StatisticTime::T15Minutes);
    while(goodsIndex_[player] != statistic.currentIndex)
    {
        goodsIndex_[player] = incrStatIndex(goodsIndex_[player]);
        auto& goods = course_.counts[player].goods;
        for(unsigned good = 0; good < goods.size(); ++good)
            goods[good] += statistic.merchandiseData[good][goodsIndex_[player]];
    }
}

void Recorder::onGameFrame()
{
    for(unsigned i = 0; i < course_.counts.size(); ++i)
    {
        const unsigned numSoldiers = countSoldiers(i);
        if(numSoldiers > numSoldiers_[i])
            course_.counts[i].recruited += numSoldiers - numSoldiers_[i];
        else
            course_.counts[i].lostSoldiers += numSoldiers_[i] - numSoldiers;
        numSoldiers_[i] = numSoldiers;
        countGoods(i);
    }
}

uint8_t Recorder::getKnownBuildingOwner(const uint32_t node) const
{
    const auto it = std::find_if(open_.buildings.rbegin(), open_.buildings.rend(),
                                 [node](const NodeChange& change) { return change.node == node; });
    return it != open_.buildings.rend() ? it->owner : buildings_[node];
}

void Recorder::onNote(const NodeNote& note)
{
    if(note.type != NodeNote::Owner)
        return;
    closeOldStep();
    open_.land.push_back({getNodeIndex(course_.mapSize, note.pos), world_.getNode(note.pos).owner});
}

void Recorder::onNote(const BuildingNote& note)
{
    const uint32_t node = getNodeIndex(course_.mapSize, note.pos);
    auto owner = static_cast<uint8_t>(note.player + 1);
    switch(note.type)
    {
        case BuildingNote::Constructed: ++course_.counts[note.player].built; break;
        case BuildingNote::Captured:
        {
            // (also sent when the first own soldiers move in)
            const uint8_t oldOwner = getKnownBuildingOwner(node);
            if(oldOwner && oldOwner != owner)
                ++course_.counts[note.player].captured;
            break;
        }
        case BuildingNote::Destroyed: owner = 0; break;
        case BuildingNote::Lost:
        case BuildingNote::NoRessources:
        case BuildingNote::LuaOrder:
        case BuildingNote::LostLand: return;
    }
    closeOldStep();
    open_.buildings.push_back({node, owner});
}

void Recorder::closeOldStep()
{
    const unsigned gf = getGF();
    if(open_.gf / STEP_LENGTH_GF != gf / STEP_LENGTH_GF)
        closeStep();
    open_.gf = gf;
}

void Recorder::closeStep()
{
    Step step;
    step.gf = open_.gf;
    step.land = applyChanges(std::exchange(open_.land, {}), land_);
    step.buildings = applyChanges(std::exchange(open_.buildings, {}), buildings_);
    // (the first one marks the start, also without any land)
    if(course_.steps.empty() || !step.land.empty() || !step.buildings.empty())
        course_.steps.push_back(std::move(step));
}

const Course& Recorder::getCourse()
{
    onGameFrame();
    closeStep();
    course_.endGF = getGF();
    return course_;
}

bool Recorder::resume(Course older)
{
    const Course& own = getCourse();
    if(older.mapSize != own.mapSize || older.counts.size() != own.counts.size() || older.steps.empty()
       || older.endGF != own.endGF)
        return false;
    Playback playback(older);
    playback.seek(older.endGF);
    if(playback.getLand() != land_ || playback.getBuildings() != buildings_)
        return false;
    course_ = std::move(older);
    return true;
}

} // namespace graphicsMod::gameCourse
