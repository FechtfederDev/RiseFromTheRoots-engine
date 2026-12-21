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
#include "graphicsMod/farview/FarViewGoods.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewOverlay.h"
#include "graphicsMod/farview/FarViewWorkshops.h"
#include "helpers/EnumRange.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "nodeObjs/noFlag.h"
#include "gameTypes/BuildingCount.h"
#include "gameTypes/GO_Type.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <queue>
#include <unordered_map>
#include <vector>

namespace graphicsMod::farView::blueprint {

namespace {
    /// Game frames between two searches of the ways (a second at the normal speed)
    constexpr unsigned SEARCH_PERIOD_GF = 20;
    /// Most flags of buildings the ways are searched between (the pairs grow with the square)
    constexpr size_t MAX_TERMINALS = 64;
    /// At most this many buildings of a chain of the goods and roads view are joined, the nearest links first (its ways
    /// are searched from each of them once a second)
    constexpr size_t MAX_CHAIN_MEMBERS = 128;
    /// Share of the gold shimmer round the highlighted buildings in the goods and roads view, where the light of their
    /// roles tells them apart, and in the workshops view, where the spots of their productivity do
    constexpr float GOODS_SHIMMER_SHARE = 0.2f;
    /// The directions of a road from a node: East, SouthEast and SouthWest are those of RoadDir
    constexpr unsigned NUM_ROAD_DIRS = 3;
    /// The first of these directions as a Direction (the three before it are the opposite ones)
    constexpr unsigned FIRST_ROAD_DIRECTION = 3;

    struct Cache
    {
        const GameWorldBase* world = nullptr;
        unsigned period = 0, player = 0;
        Group group = Group::Wood;
        /// The goods and roads view: the chain of the good with links of suppliers instead of the group
        bool isGoods = false;
        std::vector<GoodType> goods;
        goods::Depth depth;
        bool isValid = false;
        /// The edges of the gold roads with their share of the gold
        std::unordered_map<unsigned, float> edges;
        std::vector<GoldSegment> segments;
        /// The places of the types of buildings in the chain of the goods and roads view
        goods::PlaceTable chainPlaces;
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
    void addEdges(const GameWorldBase& world, const RoadSegment& segment, const float share,
                  std::unordered_map<unsigned, float>& edges)
    {
        const auto add = [&edges, share](const unsigned key) { edges[key] = std::max(edges[key], share); };
        MapPoint pt = segment.getF1()->getPos();
        for(unsigned i = 0; i < segment.getLength(); i++)
        {
            const Direction dir = segment.getRoute(i);
            const auto value = static_cast<unsigned>(dir);
            const MapPoint next = world.getNeighbour(pt, dir);
            if(value >= FIRST_ROAD_DIRECTION)
                add(getEdgeKey(world.getWidth(), pt, static_cast<RoadDir>(value - FIRST_ROAD_DIRECTION)));
            else
                add(getEdgeKey(world.getWidth(), next, static_cast<RoadDir>(value)));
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
        c.segments.clear();
        const GameWorldBase& world = viewer.getWorld();
        if(c.player >= world.getNumPlayers())
            return;
        // The segments of the gold roads with their share of the gold, the largest of the ways over them
        std::map<const RoadSegment*, float> segments;
        // (the way back from the flag to the source of the ways, if the roads join them)
        const auto addWay = [&segments](const std::map<const noFlag*, Way>& ways, const noFlag* to, const float share) {
            for(auto it = ways.find(to); it != ways.end() && it->second.segment; it = ways.find(it->second.previous))
                segments[it->second.segment] = std::max(segments[it->second.segment], share);
        };
        if(c.isGoods)
        {
            // The goods and roads view: the ways of the links of the chain only, not between all of its buildings
            const GamePlayer& player = world.getPlayer(c.player);
            const BuildingCount count = player.getBuildingRegister().getBuildingNums();
            const auto has = [&count](const BuildingType type) { return count.buildings[type] > 0; };
            c.chainPlaces = goods::PlaceTable{};
            // (the ways from a flag, once for all goods)
            std::map<const noFlag*, std::map<const noFlag*, Way>> ways;
            const auto waysFrom = [&](const noFlag* flag) -> const std::map<const noFlag*, Way>& {
                auto it = ways.find(flag);
                if(it == ways.end())
                    it = ways.emplace(flag, getWays(*flag)).first;
                return it->second;
            };
            for(const GoodType good : c.goods)
            {
                const goods::PlaceTable chainPlaces = goods::getChainPlaces(good, c.depth, has);
                goods::mergePlaces(c.chainPlaces, chainPlaces);
                const std::vector<goods::ChainMember> members =
                  goods::getChainMembers(player, good, chainPlaces, MAX_CHAIN_MEMBERS);
                std::vector<goods::ChainPlace> places;
                for(const goods::ChainMember& member : members)
                    places.push_back(member.place);
                const auto distance = [&](const size_t from, const size_t to) -> std::optional<unsigned> {
                    const auto& found = waysFrom(members[from].building->getFlag());
                    const auto it = found.find(members[to].building->getFlag());
                    return it != found.end() ? std::optional<unsigned>(it->second.length) : std::nullopt;
                };
                for(const auto& [from, to] : goods::getLinks(good, places, distance))
                {
                    const float share =
                      std::min(goods::getLinkShare(places[from].stage), goods::getLinkShare(places[to].stage));
                    addWay(waysFrom(members[from].building->getFlag()), members[to].building->getFlag(), share);
                }
            }
        } else
        {
            const std::vector<const noFlag*> terminals = getTerminals(world.getPlayer(c.player), c.group);
            for(size_t i = 0; i + 1 < terminals.size(); i++)
            {
                const auto ways = getWays(*terminals[i]);
                for(size_t j = i + 1; j < terminals.size(); j++)
                    addWay(ways, terminals[j], 1.f);
            }
        }
        for(const auto& [segment, share] : segments)
        {
            addEdges(world, *segment, share, c.edges);
            GoldSegment gold{{segment->getF1()->getPos()}, share};
            for(unsigned i = 0; i < segment->getLength(); i++)
                gold.nodes.push_back(world.getNeighbour(gold.nodes.back(), segment->getRoute(i)));
            c.segments.push_back(std::move(gold));
        }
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
                  share(reg::Key::far_view_blueprint_glow_percent),
                  reg::value(reg::Key::far_view_blueprint_highlight_outline) != 0};
}

Accent getAccent()
{
    return showsEconomyPlan() ? Accent::Copper : Accent::Gold;
}

GoldRoads::GoldRoads(const GameWorldViewer& viewer)
{
    // (the military view as a plan has no gold roads: they would join all its buildings)
    if(!showsBlueprint() && !showsGoodsPlan())
        return;
    isActive_ = true;
    if(showsEconomyPlan())
        return;
    Cache& c = cache();
    const GameWorldBase& world = viewer.getWorld();
    const unsigned period = world.getEvMgr().getCurrentGF() / SEARCH_PERIOD_GF;
    const Group group = getGroup();
    const bool isGoods = showsGoodsPlan();
    const std::vector<GoodType> goods = goods::getGoods();
    const goods::Depth depth = goods::getParams().depth;
    if(!c.isValid || c.world != &world || c.period != period || c.group != group || c.isGoods != isGoods
       || (isGoods && (c.goods != goods || c.depth != depth)) || c.player != viewer.getPlayerId())
    {
        c.world = &world;
        c.period = period;
        c.group = group;
        c.isGoods = isGoods;
        c.goods = goods;
        c.depth = depth;
        c.player = viewer.getPlayerId();
        c.isValid = true;
        search(c, viewer);
    }
    width_ = world.getWidth();
    hasGold_ = true;
}

float GoldRoads::getShare(const MapPoint pt, const RoadDir dir) const
{
    if(!hasGold_)
        return 0.f;
    const auto& edges = cache().edges;
    const auto it = edges.find(getEdgeKey(width_, pt, dir));
    return it != edges.end() ? it->second : 0.f;
}

const goods::ChainPlace& getChainPlace(const BuildingType type)
{
    return cache().chainPlaces[type];
}

std::vector<std::pair<MapPoint, MapPoint>> getThreadPieces(const GoldSegment& segment)
{
    std::vector<std::pair<MapPoint, MapPoint>> pieces;
    for(size_t i = 0; i + 1 < segment.nodes.size(); i++)
        pieces.emplace_back(segment.nodes[i], segment.nodes[i + 1]);
    return pieces;
}

const std::vector<GoldSegment>& getGoldSegments()
{
    return cache().segments;
}

void upload(const unsigned program)
{
    const Params p = getParams();
    glUniform4f(glGetUniformLocation(program, "bpLook"), p.opacity, p.outline, p.outlineWidthPx, p.glow);
    glUniform1f(glGetUniformLocation(program, "bpHighlightOutline"), p.hasHighlightOutline ? 1.f : 0.f);
    glUniform1f(glGetUniformLocation(program, "bpCopper"), getAccent() == Accent::Copper ? 1.f : 0.f);
    glUniform1f(glGetUniformLocation(program, "bpPulse"), showsEconomyPlan() ? workshops::getPulseParams().share : 0.f);
    glUniform1f(glGetUniformLocation(program, "bpTime"), static_cast<float>(std::fmod(overlay::getSeconds(), 1000.0)));
    // (the goods and roads view tells the roles apart by the colour of their light, the workshops view the productivity
    // by that of their spots: the gold shimmer would cover it)
    glUniform1f(glGetUniformLocation(program, "bpShimmer"),
                showsGoodsPlan() || showsEconomyPlan() ? GOODS_SHIMMER_SHARE : 1.f);
}

} // namespace graphicsMod::farView::blueprint
