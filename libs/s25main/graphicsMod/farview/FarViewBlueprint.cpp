// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewBlueprint.h"
#include "BuildingRegister.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "RoadSegment.h"
#include "RttrForeachPt.h"
#include "buildings/noBaseBuilding.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewGoods.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewOverlay.h"
#include "graphicsMod/farview/FarViewWareTraffic.h"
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
#include <set>
#include <unordered_map>
#include <vector>

namespace graphicsMod::farView::blueprint {

namespace {
    using Edge = GoldRoads::Edge;

    /// Game frames between two searches of the ways (a second at the normal speed)
    constexpr unsigned SEARCH_PERIOD_GF = 20;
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
        std::vector<GoodType> goods;
        goods::Depth depth;
        bool isValid = false;
        /// The edges of the gold roads
        std::unordered_map<unsigned, Edge> edges;
        std::vector<GoldSegment> segments;
        /// The places of the types of buildings in the chain of the goods and roads view
        goods::PlaceTable chainPlaces;
        /// The roads of the chain of the workshops view, laid by setChainRoads
        std::unordered_map<unsigned, Edge> chainEdges;
        std::vector<GoldSegment> chainSegments;
        /// The traffic of the chosen goods on the roads of the chain of the goods and roads view
        wareTraffic::History wareHistory;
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
    void addEdges(const GameWorldBase& world, const RoadSegment& segment, const Edge& edge,
                  std::unordered_map<unsigned, Edge>& edges)
    {
        // (each edge belongs to one segment of a road only)
        const auto add = [&edges, &edge](const unsigned key) { edges.emplace(key, edge); };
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

    /// The gold of the segments: their edges and their ways for the threads
    void addSegments(const GameWorldBase& world, const std::map<const RoadSegment*, float>& segments,
                     std::unordered_map<unsigned, Edge>& edges, std::vector<GoldSegment>& golds)
    {
        for(const auto& [segment, share] : segments)
        {
            addEdges(world, *segment, Edge{share, golds.size()}, edges);
            GoldSegment gold{{segment->getF1()->getPos()}, segment->getRoute(0), share};
            for(unsigned i = 0; i < segment->getLength(); i++)
                gold.nodes.push_back(world.getNeighbour(gold.nodes.back(), segment->getRoute(i)));
            golds.push_back(std::move(gold));
        }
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
        c.chainPlaces = goods::PlaceTable{};
        if(c.goods.empty())
        {
            for(const RoadSegment* segment : getNetwork(world, c.player))
                segments[segment] = 1.f;
            addSegments(world, segments, c.edges, c.segments);
            return;
        }
        // (the way back from the flag to the source of the ways, if the roads join them)
        const auto addWay = [&segments](const std::map<const noFlag*, Way>& ways, const noFlag* to, const float share) {
            for(auto it = ways.find(to); it != ways.end() && it->second.segment; it = ways.find(it->second.previous))
                segments[it->second.segment] = std::max(segments[it->second.segment], share);
        };
        // The goods and roads view: the ways of the links of the chain only, not between all of its buildings
        const GamePlayer& player = world.getPlayer(c.player);
        const BuildingCount count = player.getBuildingRegister().getBuildingNums();
        const auto has = [&count](const BuildingType type) { return count.buildings[type] > 0; };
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
        addSegments(world, segments, c.edges, c.segments);
    }
} // namespace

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

std::set<const RoadSegment*> getNetwork(const GameWorldBase& world, const unsigned playerId)
{
    // (the player has no list of its flags, the map is small enough to look at each node once a search)
    std::set<const RoadSegment*> segments;
    RTTR_FOREACH_PT(MapPoint, world.getSize())
    {
        const auto* flag = world.getSpecObj<noFlag>(pt);
        if(!flag || flag->getPlayer() != playerId)
            continue;
        for(const Direction dir : helpers::EnumRange<Direction>{})
        {
            if(const RoadSegment* segment = flag->getRoute(dir))
                segments.insert(segment);
        }
    }
    return segments;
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
    if(!showsGoodsPlan() && !showsEconomyPlan())
        return;
    isActive_ = true;
    const GameWorldBase& world = viewer.getWorld();
    if(showsEconomyPlan())
    {
        isChain_ = true;
        width_ = world.getWidth();
        hasGold_ = !cache().chainEdges.empty();
        return;
    }
    Cache& c = cache();
    const unsigned period = world.getEvMgr().getCurrentGF() / SEARCH_PERIOD_GF;
    const std::vector<GoodType> goods = goods::getGoods();
    const goods::Depth depth = goods::getParams().depth;
    if(!c.isValid || c.world != &world || c.period != period || c.goods != goods || c.depth != depth
       || c.player != viewer.getPlayerId())
    {
        c.world = &world;
        c.period = period;
        c.goods = goods;
        c.depth = depth;
        c.player = viewer.getPlayerId();
        c.isValid = true;
        search(c, viewer);
    }
    width_ = world.getWidth();
    hasGold_ = true;
    isNetwork_ = goods.empty();
}

float GoldRoads::getShare(const MapPoint pt, const RoadDir dir) const
{
    const Edge* edge = findEdge(pt, dir);
    return edge ? edge->share : 0.f;
}

std::optional<size_t> GoldRoads::getSegment(const MapPoint pt, const RoadDir dir) const
{
    const Edge* edge = findEdge(pt, dir);
    return edge ? std::optional<size_t>(edge->segment) : std::nullopt;
}

const GoldRoads::Edge* GoldRoads::findEdge(const MapPoint pt, const RoadDir dir) const
{
    if(!hasGold_)
        return nullptr;
    const auto& edges = isChain_ ? cache().chainEdges : cache().edges;
    const auto it = edges.find(getEdgeKey(width_, pt, dir));
    return it != edges.end() ? &it->second : nullptr;
}

const goods::ChainPlace& getChainPlace(const BuildingType type)
{
    return cache().chainPlaces[type];
}

wareTraffic::History& getWareHistory()
{
    return cache().wareHistory;
}

const std::vector<GoldSegment>& getGoldSegments()
{
    return showsEconomyPlan() ? cache().chainSegments : cache().segments;
}

void setChainRoads(const GameWorldBase& world, const std::map<const RoadSegment*, float>& segments)
{
    Cache& c = cache();
    c.chainEdges.clear();
    c.chainSegments.clear();
    addSegments(world, segments, c.chainEdges, c.chainSegments);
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
    // (the chain of the workshops view lights its roads as the gold roads, the pulse of its workshops keeps to them)
    const bool hasChain = showsEconomyPlan() && !cache().chainSegments.empty();
    glUniform2f(glGetUniformLocation(program, "bpChain"), hasChain ? 1.f : 0.f,
                hasChain ? static_cast<float>(reg::value(reg::Key::far_view_workshop_chain_outline_percent)) / 100.f :
                           0.f);
}

} // namespace graphicsMod::farView::blueprint
