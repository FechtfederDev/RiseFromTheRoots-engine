// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewWorkshopChain.h"
#include "BuildingRegister.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "RTTR_Assert.h"
#include "RoadSegment.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobUsual.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/farview/FarViewBlueprint.h"
#include "graphicsMod/farview/FarViewGoods.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewOverlay.h"
#include "graphicsMod/farview/FarViewWorkshops.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/maplook/MapLook.h"
#include "graphicsMod/ui/UiMenuTreeMotion.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTokens.h"
#include "helpers/EnumRange.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "nodeObjs/noFlag.h"
#include "gameTypes/GO_Type.h"
#include "gameData/MapConsts.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <list>
#include <set>
#include <tuple>

namespace graphicsMod::farView::workshopChain {

namespace {
    namespace tok = uiTokens;
    namespace motion = uiMenuTree::motion;

    /// Game frames between two searches of the links (a second at the normal speed)
    constexpr unsigned SEARCH_PERIOD_GF = 20;
    /// At most this many links to consumers: a farm feeds four types of them
    constexpr size_t MAX_CONSUMERS = 6;
    /// At most this many links in the chain of a type: a type built often reaches half the economy over a few links
    constexpr size_t MAX_LINKS = 160;
    /// Width of the lit road, of the pulse and of its glow in pixels of the interface
    constexpr float ROAD_PX = 3.f;
    constexpr float PULSE_PX = 4.f;
    constexpr float GLOW_PX = 14.f;
    /// Share of the opacity of the lit road and of the glow of the pulse
    constexpr float ROAD_SHARE = 0.45f;
    constexpr float GLOW_SHARE = 0.35f;
    /// Length of the pulse and the speed it runs at, in pixels of the interface and per second
    constexpr float PULSE_LENGTH_PX = 60.f;
    constexpr float PULSE_SPEED_PX = 240.f;
    /// Radius of the light round the chosen workshop and round its partners in pixels of the interface
    constexpr float CHOSEN_PX = 46.f;
    constexpr float PARTNER_PX = 26.f;
    /// The goods go to the chosen workshop in bronze and from it in patina (as the consumers of the goods and roads
    /// view)
    constexpr tok::Rgba SUPPLY(0xf2, 0xb8, 0x5a, 0xff);
    constexpr tok::Rgba DELIVERY(0x58, 0xd0, 0xb0, 0xff);
    constexpr tok::Rgba CHOSEN(0xff, 0xe2, 0xa8, 0xff);
    /// Depth of the chain of the goods and roads view in which a building needs a good straight on
    constexpr goods::Depth DIRECT{0, 1};

    struct State
    {
        std::optional<BuildingType> chosen;
        /// The links found last, for the world, the game frame period, the links set and the chosen type
        const GameWorldBase* world = nullptr;
        unsigned period = 0;
        std::pair<unsigned, unsigned> numLinks;
        bool isValid = false;
        std::vector<Link> links;
        /// The buildings drawn in this frame by their node, to place the chain from: a way is placed from a building
        /// at one of its ends, so no wrap of the map lies between them
        std::map<MapPoint, PointF, MapPointLess> drawn;
    };

    State& state()
    {
        static State s;
        return s;
    }

    /// The nodes of the way over the roads from the flag to the source of the ways, both flags included
    std::vector<MapPoint> getWayNodes(const GameWorldBase& world, const std::map<const noFlag*, blueprint::Way>& ways,
                                      const noFlag* to)
    {
        std::vector<MapPoint> nodes{to->getPos()};
        for(auto it = ways.find(to); it != ways.end() && it->second.segment; it = ways.find(it->second.previous))
        {
            const RoadSegment& segment = *it->second.segment;
            std::vector<MapPoint> along{segment.getF1()->getPos()};
            for(unsigned i = 0; i < segment.getLength(); i++)
                along.push_back(world.getNeighbour(along.back(), segment.getRoute(i)));
            // (the way runs from the flag back to the one before it)
            if(segment.getF1() == it->first)
                along.erase(along.begin());
            else
            {
                along.pop_back();
                std::reverse(along.begin(), along.end());
            }
            nodes.insert(nodes.end(), along.begin(), along.end());
        }
        return nodes;
    }

    /// A partner found: its building and the length of the way to it
    struct Found
    {
        const noBaseBuilding* building = nullptr;
        unsigned length = std::numeric_limits<unsigned>::max();
    };

    void keepNearer(Found& found, const noBaseBuilding& building, const std::map<const noFlag*, blueprint::Way>& ways)
    {
        const auto it = ways.find(building.getFlag());
        if(it != ways.end() && it->second.length < found.length)
            found = Found{&building, it->second.length};
    }

    /// A link with the building of the partner it leads to or comes from
    struct PartnerLink
    {
        Link link;
        const noBaseBuilding* partner;
    };

    Link makeLink(const GameWorldBase& world, const std::map<const noFlag*, blueprint::Way>& ways,
                  const noBaseBuilding& building, const noBaseBuilding& partner, const bool isSupply,
                  const GoodType good)
    {
        // From the partner to the chosen workshop, turned round for a delivery
        Link link{isSupply, good, {partner.getPos()}};
        const std::vector<MapPoint> way = getWayNodes(world, ways, partner.getFlag());
        link.nodes.insert(link.nodes.end(), way.begin(), way.end());
        link.nodes.push_back(building.getPos());
        if(!isSupply)
            std::reverse(link.nodes.begin(), link.nodes.end());
        return link;
    }

    /// The building drawn at an end of the nodes, else any drawn
    std::pair<MapPoint, PointF> getAnchor(const std::map<MapPoint, PointF, MapPointLess>& drawn,
                                          const std::vector<MapPoint>& nodes)
    {
        RTTR_Assert(!drawn.empty() && !nodes.empty());
        for(const MapPoint end : {nodes.front(), nodes.back()})
        {
            if(const auto it = drawn.find(end); it != drawn.end())
                return *it;
        }
        return *drawn.begin();
    }

    /// The points of the nodes of a link in pixels of the world, placed from the anchor drawn
    std::vector<PointF> getPoints(const GameWorldBase& world, const std::pair<MapPoint, PointF>& anchor,
                                  const std::vector<MapPoint>& nodes)
    {
        const Position mapSize(world.getWidth() * TR_W, world.getHeight() * TR_H);
        const auto getWay = [&](const MapPoint a, const MapPoint b) {
            Position way = world.getNodePos(b) - world.getNodePos(a);
            way.x = math::wrapShortest(way.x, mapSize.x);
            way.y = math::wrapShortest(way.y, mapSize.y);
            return PointF(static_cast<float>(way.x), static_cast<float>(way.y));
        };
        std::vector<PointF> points;
        points.reserve(nodes.size());
        PointF pos = anchor.second + getWay(anchor.first, nodes.front());
        for(size_t i = 0; i < nodes.size(); i++)
        {
            if(i > 0)
                pos = pos + getWay(nodes[i - 1], nodes[i]);
            points.push_back(pos);
        }
        return points;
    }

    /// The parts of the runs whose roads are not lit yet in the colour of the link, and marks them lit: a road shared
    /// by the links of many workshops is lit once
    std::vector<std::vector<size_t>> getUnlitRuns(const GameWorldBase& world, const Link& link,
                                                  const std::vector<std::vector<size_t>>& runs,
                                                  std::set<std::tuple<bool, unsigned, unsigned>>& lit)
    {
        std::vector<std::vector<size_t>> unlit;
        for(const std::vector<size_t>& run : runs)
        {
            unlit.emplace_back();
            for(size_t k = 0; k + 1 < run.size(); k++)
            {
                const unsigned a = world.getIdx(link.nodes[run[k]]);
                const unsigned b = world.getIdx(link.nodes[run[k + 1]]);
                if(lit.emplace(link.isSupply, std::min(a, b), std::max(a, b)).second)
                {
                    if(unlit.back().empty())
                        unlit.back().push_back(run[k]);
                    unlit.back().push_back(run[k + 1]);
                } else if(!unlit.back().empty())
                    unlit.emplace_back();
            }
            if(unlit.back().empty())
                unlit.pop_back();
        }
        return unlit;
    }

    /// The parts of a link the viewer may see: runs of nodes on his own land that he sees
    std::vector<std::vector<size_t>> getSeenRuns(const GameWorldViewer& viewer, const std::vector<MapPoint>& nodes)
    {
        std::vector<std::vector<size_t>> runs(1);
        for(size_t i = 0; i < nodes.size(); i++)
        {
            const bool isSeen = viewer.getVisibility(nodes[i]) == Visibility::Visible
                                && isOwnLand(viewer.getPlayerId(), viewer.getWorld().getNode(nodes[i]).owner);
            if(isSeen)
                runs.back().push_back(i);
            else if(!runs.back().empty())
                runs.emplace_back();
        }
        if(runs.back().empty())
            runs.pop_back();
        return runs;
    }
} // namespace

Params getParams()
{
    return Params{static_cast<float>(reg::value(reg::Key::far_view_workshop_chain_percent)) / 100.f,
                  static_cast<float>(reg::value(reg::Key::far_view_workshop_chain_pulse_percent)) / 100.f,
                  static_cast<float>(std::max(1, reg::value(reg::Key::far_view_workshop_chain_period_s))),
                  static_cast<unsigned>(reg::value(reg::Key::far_view_workshop_chain_supply_links)),
                  static_cast<unsigned>(reg::value(reg::Key::far_view_workshop_chain_consumer_links))};
}

std::vector<GoodType> getInputs(const BuildingType type)
{
    std::vector<GoodType> inputs;
    for(const GoodType good : goods::GOODS)
    {
        const goods::ChainPlace place = goods::getPlace(good, type, DIRECT);
        if(place.role == ChainRole::Consumer && place.stage == 1)
            inputs.push_back(good);
    }
    return inputs;
}

std::vector<GoodType> getOutputs(const BuildingType type)
{
    std::vector<GoodType> outputs;
    for(const GoodType good : goods::GOODS)
    {
        if(goods::getPlace(good, type, DIRECT).role == ChainRole::Producer)
            outputs.push_back(good);
    }
    return outputs;
}

std::vector<BuildingType> getProducers(const GoodType good)
{
    std::vector<BuildingType> types;
    for(const BuildingType type : helpers::EnumRange<BuildingType>{})
    {
        if(goods::getPlace(good, type, DIRECT).role == ChainRole::Producer)
            types.push_back(type);
    }
    return types;
}

std::vector<BuildingType> getConsumers(const GoodType good)
{
    std::vector<BuildingType> types;
    for(const BuildingType type : helpers::EnumRange<BuildingType>{})
    {
        const goods::ChainPlace place = goods::getPlace(good, type, DIRECT);
        if(place.role == ChainRole::Consumer && place.stage == 1)
            types.push_back(type);
    }
    return types;
}

namespace {
    using Ways = std::map<const noFlag*, blueprint::Way>;

    /// For each good the workshop needs the nearest own workshop making it, else the nearest store holding it
    std::vector<PartnerLink> getSupplies(const GameWorldBase& world, const BuildingRegister& buildings,
                                         const nobUsual& building, const Ways& ways)
    {
        std::vector<PartnerLink> links;
        for(const GoodType good : getInputs(building.getBuildingType()))
        {
            Found found;
            for(const BuildingType type : getProducers(good))
            {
                for(const nobUsual* producer : buildings.getBuildings(type))
                {
                    if(producer != &building)
                        keepNearer(found, *producer, ways);
                }
            }
            if(!found.building)
            {
                for(const nobBaseWarehouse* store : buildings.getStorehouses())
                {
                    if(store->getNumVisualWares(good) > 0)
                        keepNearer(found, *store, ways);
                }
            }
            if(found.building)
                links.push_back({makeLink(world, ways, building, *found.building, true, good), found.building});
        }
        return links;
    }

    /// For each good the workshop makes the nearest own workshop of each type needing it, else the nearest store; at
    /// most maxConsumers, the nearest first
    std::vector<PartnerLink> getDeliveries(const GameWorldBase& world, const BuildingRegister& buildings,
                                           const nobUsual& building, const Ways& ways, const size_t maxConsumers)
    {
        std::vector<std::pair<Found, GoodType>> deliveries;
        for(const GoodType good : getOutputs(building.getBuildingType()))
        {
            bool hasConsumer = false;
            for(const BuildingType type : getConsumers(good))
            {
                Found found;
                for(const nobUsual* consumer : buildings.getBuildings(type))
                {
                    if(consumer != &building)
                        keepNearer(found, *consumer, ways);
                }
                if(found.building)
                {
                    deliveries.emplace_back(found, good);
                    hasConsumer = true;
                }
            }
            // (what no workshop needs goes to a store, as stones and boards to the building sites)
            if(!hasConsumer)
            {
                Found store;
                for(const nobBaseWarehouse* warehouse : buildings.getStorehouses())
                    keepNearer(store, *warehouse, ways);
                if(store.building)
                    deliveries.emplace_back(store, good);
            }
        }
        std::stable_sort(deliveries.begin(), deliveries.end(),
                         [](const auto& a, const auto& b) { return a.first.length < b.first.length; });
        if(deliveries.size() > maxConsumers)
            deliveries.resize(maxConsumers);
        std::vector<PartnerLink> links;
        for(const auto& [found, good] : deliveries)
            links.push_back({makeLink(world, ways, building, *found.building, false, good), found.building});
        return links;
    }
} // namespace

std::vector<Link> getLinks(const GameWorldBase& world, const GamePlayer& player, const nobUsual& building,
                           const size_t maxConsumers)
{
    const Ways ways = blueprint::getWays(*building.getFlag());
    const BuildingRegister& buildings = player.getBuildingRegister();
    std::vector<Link> links;
    for(PartnerLink& found : getSupplies(world, buildings, building, ways))
        links.push_back(std::move(found.link));
    for(PartnerLink& found : getDeliveries(world, buildings, building, ways, maxConsumers))
        links.push_back(std::move(found.link));
    return links;
}

std::vector<Link> getChainLinks(const GameWorldBase& world, const GamePlayer& player, const BuildingType type,
                                const unsigned supplyLinks, const unsigned consumerLinks, const size_t maxConsumers,
                                const size_t maxLinks)
{
    const BuildingRegister& buildings = player.getBuildingRegister();
    std::vector<Link> links;
    // Link by link away from the workshops of the type, back to the suppliers or on to the consumers
    const auto follow = [&](const bool isSupply, const unsigned numLinks) {
        const size_t first = links.size();
        const std::list<nobUsual*>& ofType = buildings.getBuildings(type);
        std::vector<const nobUsual*> stage(ofType.begin(), ofType.end());
        std::set<const noBaseBuilding*> isFollowed(stage.begin(), stage.end());
        for(unsigned linkNo = 1; linkNo <= numLinks && !stage.empty(); linkNo++)
        {
            std::vector<const nobUsual*> next;
            for(const nobUsual* building : stage)
            {
                const Ways ways = blueprint::getWays(*building->getFlag());
                for(PartnerLink& found : isSupply ? getSupplies(world, buildings, *building, ways) :
                                                    getDeliveries(world, buildings, *building, ways, maxConsumers))
                {
                    if(links.size() - first >= maxLinks)
                        return;
                    found.link.stage = linkNo;
                    links.push_back(std::move(found.link));
                    // (stores end the chain)
                    if(found.partner->getGOT() == GO_Type::NobUsual && isFollowed.insert(found.partner).second)
                        next.push_back(static_cast<const nobUsual*>(found.partner));
                }
            }
            stage = std::move(next);
        }
    };
    follow(true, supplyLinks);
    follow(false, consumerLinks);
    return links;
}

void choose(const GameWorldViewer& viewer, const MapPoint pt)
{
    State& s = state();
    if(!showsEconomyPlan() || getParams().opacity <= 0.f)
        return;
    const auto* building = viewer.getWorld().getSpecObj<nobUsual>(pt);
    if(building && building->getGOT() == GO_Type::NobUsual && building->getPlayer() == viewer.getPlayerId())
    {
        if(s.chosen != building->getBuildingType())
            s.isValid = false;
        s.chosen = building->getBuildingType();
    } else
        forget();
}

std::optional<BuildingType> getChosen()
{
    return state().chosen;
}

void forget()
{
    state().chosen.reset();
    state().isValid = false;
    state().links.clear();
}

void beginFrame()
{
    state().drawn.clear();
}

void addDrawn(const MapPoint pt, const PointF& pos)
{
    State& s = state();
    if(s.chosen)
        s.drawn.emplace(pt, pos);
}

void draw(const frame::FrameContext& context)
{
    State& s = state();
    const Params p = getParams();
    if(!s.chosen || s.drawn.empty() || !showsEconomyPlan() || p.opacity <= 0.f || !context.world.viewer
       || !mapLook::isGlowing(context))
        return;
    const GameWorldViewer& viewer = *context.world.viewer;
    const GameWorldBase& world = viewer.getWorld();
    const GamePlayer& player = world.getPlayer(viewer.getPlayerId());
    const unsigned period = world.getEvMgr().getCurrentGF() / SEARCH_PERIOD_GF;
    const std::pair<unsigned, unsigned> numLinks(p.supplyLinks, p.consumerLinks);
    if(!s.isValid || s.world != &world || s.period != period || s.numLinks != numLinks)
    {
        s.links = getChainLinks(world, player, *s.chosen, p.supplyLinks, p.consumerLinks, MAX_CONSUMERS, MAX_LINKS);
        s.world = &world;
        s.period = period;
        s.numLinks = numLinks;
        s.isValid = true;
    }
    const float perPixel = workshops::getWorldPxPerInterfacePx(context);
    const float scale = context.world.zoom * context.world.screenPerView;
    const auto seconds = static_cast<float>(std::fmod(overlay::getSeconds(), 1000.0));
    uiPainter::Batch batch;
    // The workshops of the type and each partner glow once
    std::set<unsigned> isGlowing;
    for(const nobUsual* building : player.getBuildingRegister().getBuildings(*s.chosen))
    {
        isGlowing.insert(world.getIdx(building->getPos()));
        if(const auto it = s.drawn.find(building->getPos()); it != s.drawn.end())
            batch.glow(it->second, CHOSEN_PX * perPixel, tok::withAlpha(CHOSEN, p.opacity));
    }
    std::set<std::tuple<bool, unsigned, unsigned>> lit;
    for(const Link& link : s.links)
    {
        const tok::Rgba color = link.isSupply ? SUPPLY : DELIVERY;
        const float opacity = p.opacity * goods::getLinkShare(static_cast<int>(link.stage));
        const std::vector<PointF> points = getPoints(world, getAnchor(s.drawn, link.nodes), link.nodes);
        const PointF partner = link.isSupply ? points.front() : points.back();
        const MapPoint partnerPt = link.isSupply ? link.nodes.front() : link.nodes.back();
        if(viewer.getVisibility(partnerPt) == Visibility::Visible && isGlowing.insert(world.getIdx(partnerPt)).second)
            batch.glow(partner, PARTNER_PX * perPixel, tok::withAlpha(color, opacity));
        const std::vector<std::vector<size_t>> seen = getSeenRuns(viewer, link.nodes);
        for(const std::vector<size_t>& run : getUnlitRuns(world, link, seen, lit))
        {
            std::vector<PointF> part;
            for(const size_t i : run)
                part.push_back(points[i]);
            batch.taperedLine(part, std::vector<float>(part.size(), ROAD_PX * perPixel),
                              tok::withAlpha(color, opacity * ROAD_SHARE), scale);
        }
        if(p.pulse <= 0.f)
            continue;
        // The pulse runs along the whole way: those to the workshop arrive when those from it leave
        const std::vector<float> lengths = motion::getArcLengths(points);
        const motion::Pulse pulse{link.isSupply ? 0.f : p.period / 2.f, p.period, PULSE_SPEED_PX * perPixel,
                                  PULSE_LENGTH_PX * perPixel};
        const std::optional<motion::Span> span = motion::getPulse(pulse, lengths.back(), seconds);
        if(!span)
            continue;
        for(const std::vector<size_t>& run : seen)
        {
            if(run.size() < 2 || span->to <= lengths[run.front()] || span->from >= lengths[run.back()])
                continue;
            std::vector<PointF> part;
            std::vector<float> partLengths;
            for(const size_t i : run)
            {
                part.push_back(points[i]);
                // (the lengths of the part start where the part starts on the way)
                partLengths.push_back(lengths[i] - lengths[run.front()]);
            }
            const motion::Span inPart{std::max(span->from, lengths[run.front()]) - lengths[run.front()],
                                      std::min(span->to, lengths[run.back()]) - lengths[run.front()]};
            const std::vector<PointF> head = motion::cutPolyline(part, partLengths, inPart);
            if(head.size() < 2)
                continue;
            // A glow round the pulse, brightest at its head
            const std::vector<float> headLengths = motion::getArcLengths(head);
            std::vector<float> glowWidths(head.size()), widths(head.size());
            for(size_t i = 0; i < head.size(); i++)
            {
                const float along = headLengths.back() > 0.f ? headLengths[i] / headLengths.back() : 1.f;
                glowWidths[i] = GLOW_PX * perPixel * along;
                widths[i] = PULSE_PX * perPixel * along;
            }
            batch.taperedLine(head, glowWidths, tok::withAlpha(color, opacity * p.pulse * GLOW_SHARE), scale);
            batch.taperedLine(head, widths, tok::withAlpha(CHOSEN, opacity * p.pulse), scale);
        }
    }
    glPushAttrib(GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT | GL_CURRENT_BIT);
    glEnable(GL_BLEND);
    // The chain shines: its light is added to the map
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    batch.draw();
    glPopAttrib();
}

} // namespace graphicsMod::farView::workshopChain
