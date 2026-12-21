// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewBlueprint.h"
#include "BuildingRegister.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "RoadSegment.h"
#include "buildings/nobMilitary.h"
#include "buildings/nobUsual.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewOverlay.h"
#include "helpers/EnumRange.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "nodeObjs/noFlag.h"
#include "gameTypes/GO_Type.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <queue>
#include <set>
#include <unordered_set>
#include <vector>

namespace graphicsMod::farView::blueprint {

namespace {
    /// Game frames between two searches of the ways (a second at the normal speed)
    constexpr unsigned SEARCH_PERIOD_GF = 20;
    /// Most flags of buildings the ways are searched between (the pairs grow with the square)
    constexpr size_t MAX_TERMINALS = 64;
    /// The directions of a road from a node: East, SouthEast and SouthWest are those of RoadDir
    constexpr unsigned NUM_ROAD_DIRS = 3;
    /// The first of these directions as a Direction (the three before it are the opposite ones)
    constexpr unsigned FIRST_ROAD_DIRECTION = 3;

    struct Cache
    {
        const GameWorldBase* world = nullptr;
        unsigned period = 0, player = 0;
        Group group = Group::Wood;
        bool isValid = false;
        std::unordered_set<unsigned> edges;
    };

    Cache& cache()
    {
        static Cache c;
        return c;
    }

    unsigned getEdgeKey(const unsigned width, const MapPoint pt, const RoadDir dir)
    {
        return (((pt.y * width) + pt.x) * NUM_ROAD_DIRS) + static_cast<unsigned>(dir);
    }

    /// Adds the edges of a segment of a road: each as the road from a node in one of the three RoadDirs
    void addEdges(const GameWorldBase& world, const RoadSegment& segment, std::unordered_set<unsigned>& edges)
    {
        MapPoint pt = segment.getF1()->getPos();
        for(unsigned i = 0; i < segment.getLength(); i++)
        {
            const Direction dir = segment.getRoute(i);
            const auto value = static_cast<unsigned>(dir);
            const MapPoint next = world.getNeighbour(pt, dir);
            if(value >= FIRST_ROAD_DIRECTION)
                edges.insert(getEdgeKey(world.getWidth(), pt, static_cast<RoadDir>(value - FIRST_ROAD_DIRECTION)));
            else
                edges.insert(getEdgeKey(world.getWidth(), next, static_cast<RoadDir>(value)));
            pt = next;
        }
    }

    /// The flags in front of the buildings of the player that are highlighted
    std::vector<const noFlag*> getTerminals(const GamePlayer& player, const Group group)
    {
        std::vector<const noFlag*> flags;
        const auto add = [&flags](const noBaseBuilding& building) {
            const noFlag* flag = building.getFlag();
            if(flag && flags.size() < MAX_TERMINALS && std::ranges::find(flags, flag) == flags.end())
                flags.push_back(flag);
        };
        const BuildingRegister& buildings = player.getBuildingRegister();
        if(group == Group::Military)
        {
            for(const nobMilitary* building : buildings.getMilitaryBuildings())
                add(*building);
            return flags;
        }
        for(const BuildingType type : helpers::EnumRange<BuildingType>{})
        {
            if(!isInGroup(group, type))
                continue;
            for(const nobUsual* building : buildings.getBuildings(type))
                add(*building);
        }
        return flags;
    }

    struct Way
    {
        const noFlag* previous = nullptr;
        const RoadSegment* segment = nullptr;
        unsigned length = 0;
    };

    /// The shortest ways from a flag over the roads to all flags it reaches
    std::map<const noFlag*, Way> getWays(const noFlag& source)
    {
        std::map<const noFlag*, Way> ways;
        using Entry = std::pair<unsigned, const noFlag*>;
        std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
        ways[&source] = Way{};
        open.emplace(0u, &source);
        while(!open.empty())
        {
            const auto [length, flag] = open.top();
            open.pop();
            if(length > ways[flag].length)
                continue;
            for(const Direction dir : helpers::EnumRange<Direction>{})
            {
                const RoadSegment* segment = flag->getRoute(dir);
                if(!segment)
                    continue;
                // (the road from a flag to its building ends in a building, not in a flag)
                const noRoadNode* end = segment->getF1() == flag ? segment->getF2() : segment->getF1();
                if(end->getGOT() != GO_Type::Flag)
                    continue;
                const auto* other = static_cast<const noFlag*>(end);
                const unsigned total = length + segment->getLength();
                const auto found = ways.find(other);
                if(found != ways.end() && found->second.length <= total)
                    continue;
                ways[other] = Way{flag, segment, total};
                open.emplace(total, other);
            }
        }
        return ways;
    }

    void search(Cache& c, const GameWorldViewer& viewer)
    {
        c.edges.clear();
        const GameWorldBase& world = viewer.getWorld();
        if(c.player >= world.getNumPlayers())
            return;
        const std::vector<const noFlag*> terminals = getTerminals(world.getPlayer(c.player), c.group);
        std::set<const RoadSegment*> segments;
        for(size_t i = 0; i + 1 < terminals.size(); i++)
        {
            const auto ways = getWays(*terminals[i]);
            for(size_t j = i + 1; j < terminals.size(); j++)
            {
                // (the way back from the other flag to this one, if the roads join them)
                for(auto it = ways.find(terminals[j]); it != ways.end() && it->second.segment;
                    it = ways.find(it->second.previous))
                    segments.insert(it->second.segment);
            }
        }
        for(const RoadSegment* segment : segments)
            addEdges(world, *segment, c.edges);
    }
} // namespace

Group getGroup()
{
    const int value = reg::value(reg::Key::far_view_blueprint_group);
    return value >= 0 && value < static_cast<int>(NUM_GROUPS) ? static_cast<Group>(value) : Group::Wood;
}

bool isInGroup(const Group group, const BuildingType type)
{
    switch(group)
    {
        case Group::Wood:
            return type == BuildingType::Woodcutter || type == BuildingType::Forester || type == BuildingType::Sawmill;
        case Group::Stone: return type == BuildingType::Quarry || type == BuildingType::GraniteMine;
        case Group::Food:
            switch(type)
            {
                case BuildingType::Farm:
                case BuildingType::Fishery:
                case BuildingType::Hunter:
                case BuildingType::Mill:
                case BuildingType::Bakery:
                case BuildingType::Brewery:
                case BuildingType::Slaughterhouse:
                case BuildingType::PigFarm:
                case BuildingType::DonkeyBreeder:
                case BuildingType::Well:
                case BuildingType::Vineyard:
                case BuildingType::Winery: return true;
                default: return false;
            }
        case Group::Metal:
            switch(type)
            {
                case BuildingType::CoalMine:
                case BuildingType::IronMine:
                case BuildingType::GoldMine:
                case BuildingType::Ironsmelter:
                case BuildingType::Metalworks:
                case BuildingType::Armory:
                case BuildingType::Mint:
                case BuildingType::Charburner:
                case BuildingType::Skinner:
                case BuildingType::Tannery:
                case BuildingType::LeatherWorks: return true;
                default: return false;
            }
        case Group::Military: return false;
    }
    return false;
}

bool isHighlighted(const unsigned viewerId, const unsigned ownerId, const Group group, const BuildingType type)
{
    if(!isOwnLand(viewerId, ownerId + 1u))
        return false;
    switch(type)
    {
        case BuildingType::Barracks:
        case BuildingType::Guardhouse:
        case BuildingType::Watchtower:
        case BuildingType::Fortress: return group == Group::Military;
        default: return isInGroup(group, type);
    }
}

Params getParams()
{
    const auto share = [](const reg::Key key) { return static_cast<float>(reg::value(key)) / 100.f; };
    return Params{share(reg::Key::far_view_blueprint_opacity_percent),
                  share(reg::Key::far_view_blueprint_outline_percent),
                  static_cast<float>(reg::value(reg::Key::far_view_blueprint_outline_px)),
                  share(reg::Key::far_view_blueprint_glow_percent)};
}

GoldRoads::GoldRoads(const GameWorldViewer& viewer)
{
    if(!showsBlueprint())
        return;
    Cache& c = cache();
    const GameWorldBase& world = viewer.getWorld();
    const unsigned period = world.getEvMgr().getCurrentGF() / SEARCH_PERIOD_GF;
    const Group group = getGroup();
    if(!c.isValid || c.world != &world || c.period != period || c.group != group || c.player != viewer.getPlayerId())
    {
        c.world = &world;
        c.period = period;
        c.group = group;
        c.player = viewer.getPlayerId();
        c.isValid = true;
        search(c, viewer);
    }
    width_ = world.getWidth();
    isActive_ = true;
}

float GoldRoads::getShare(const MapPoint pt, const RoadDir dir) const
{
    return cache().edges.count(getEdgeKey(width_, pt, dir)) ? 1.f : 0.f;
}

void upload(const unsigned program)
{
    const Params p = getParams();
    glUniform4f(glGetUniformLocation(program, "bpLook"), p.opacity, p.outline, p.outlineWidthPx, p.glow);
    glUniform1f(glGetUniformLocation(program, "bpTime"), static_cast<float>(std::fmod(overlay::getSeconds(), 1000.0)));
}

} // namespace graphicsMod::farView::blueprint
