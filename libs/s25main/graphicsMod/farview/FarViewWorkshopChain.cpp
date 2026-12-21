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

namespace graphicsMod::farView::workshopChain {

namespace {
    namespace tok = uiTokens;
    namespace motion = uiMenuTree::motion;

    /// Game frames between two searches of the links (a second at the normal speed)
    constexpr unsigned SEARCH_PERIOD_GF = 20;
    /// At most this many links to consumers: a farm feeds four types of them
    constexpr size_t MAX_CONSUMERS = 6;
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
        std::optional<MapPoint> chosen;
        /// The links found last, for the world, the game frame period and the chosen workshop
        const GameWorldBase* world = nullptr;
        unsigned period = 0;
        bool isValid = false;
        std::vector<Link> links;
        /// A building drawn in this frame, to place the chain from
        std::optional<std::pair<MapPoint, PointF>> anchor;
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
                  static_cast<float>(std::max(1, reg::value(reg::Key::far_view_workshop_chain_period_s)))};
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

std::vector<Link> getLinks(const GameWorldBase& world, const GamePlayer& player, const nobUsual& building,
                           const size_t maxConsumers)
{
    std::vector<Link> links;
    const std::map<const noFlag*, blueprint::Way> ways = blueprint::getWays(*building.getFlag());
    const BuildingRegister& buildings = player.getBuildingRegister();
    const auto nearestStore = [&](const std::optional<GoodType> holding) {
        Found found;
        for(const nobBaseWarehouse* store : buildings.getStorehouses())
        {
            if(!holding || store->getNumVisualWares(*holding) > 0)
                keepNearer(found, *store, ways);
        }
        return found;
    };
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
            found = nearestStore(good);
        if(found.building)
            links.push_back(makeLink(world, ways, building, *found.building, true, good));
    }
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
            const Found store = nearestStore(std::nullopt);
            if(store.building)
                deliveries.emplace_back(store, good);
        }
    }
    std::stable_sort(deliveries.begin(), deliveries.end(),
                     [](const auto& a, const auto& b) { return a.first.length < b.first.length; });
    if(deliveries.size() > maxConsumers)
        deliveries.resize(maxConsumers);
    for(const auto& [found, good] : deliveries)
        links.push_back(makeLink(world, ways, building, *found.building, false, good));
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
        if(s.chosen != building->getPos())
            s.isValid = false;
        s.chosen = building->getPos();
    } else
        forget();
}

std::optional<MapPoint> getChosen()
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
    state().anchor.reset();
}

void addDrawn(const MapPoint pt, const PointF& pos)
{
    State& s = state();
    // (the chosen workshop places it best: no wrap of the map lies between it and its roads)
    if(s.chosen && (!s.anchor || pt == *s.chosen))
        s.anchor.emplace(pt, pos);
}

void draw(const frame::FrameContext& context)
{
    State& s = state();
    const Params p = getParams();
    if(!s.chosen || !s.anchor || !showsEconomyPlan() || p.opacity <= 0.f || !context.world.viewer
       || !mapLook::isGlowing(context))
        return;
    const GameWorldViewer& viewer = *context.world.viewer;
    const GameWorldBase& world = viewer.getWorld();
    const auto* building = world.getSpecObj<nobUsual>(*s.chosen);
    // (the workshop burnt down or was taken)
    if(!building || building->getGOT() != GO_Type::NobUsual || building->getPlayer() != viewer.getPlayerId())
    {
        forget();
        return;
    }
    const unsigned period = world.getEvMgr().getCurrentGF() / SEARCH_PERIOD_GF;
    if(!s.isValid || s.world != &world || s.period != period)
    {
        s.links = getLinks(world, world.getPlayer(viewer.getPlayerId()), *building, MAX_CONSUMERS);
        s.world = &world;
        s.period = period;
        s.isValid = true;
    }
    const float perPixel = workshops::getWorldPxPerInterfacePx(context);
    const float scale = context.world.zoom * context.world.screenPerView;
    const auto seconds = static_cast<float>(std::fmod(overlay::getSeconds(), 1000.0));
    glPushAttrib(GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT | GL_CURRENT_BIT);
    glEnable(GL_BLEND);
    // The chain shines: its light is added to the map
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    const std::vector<PointF> chosen = getPoints(world, *s.anchor, {*s.chosen});
    uiPainter::glow(chosen.front(), CHOSEN_PX * perPixel, tok::withAlpha(CHOSEN, p.opacity));
    for(const Link& link : s.links)
    {
        const tok::Rgba color = link.isSupply ? SUPPLY : DELIVERY;
        const std::vector<PointF> points = getPoints(world, *s.anchor, link.nodes);
        const PointF partner = link.isSupply ? points.front() : points.back();
        const MapPoint partnerPt = link.isSupply ? link.nodes.front() : link.nodes.back();
        if(viewer.getVisibility(partnerPt) == Visibility::Visible)
            uiPainter::glow(partner, PARTNER_PX * perPixel, tok::withAlpha(color, p.opacity));
        // The pulse runs along the whole way: those to the workshop arrive when those from it leave
        const std::vector<float> lengths = motion::getArcLengths(points);
        const motion::Pulse pulse{link.isSupply ? 0.f : p.period / 2.f, p.period, PULSE_SPEED_PX * perPixel,
                                  PULSE_LENGTH_PX * perPixel};
        const std::optional<motion::Span> span =
          p.pulse > 0.f ? motion::getPulse(pulse, lengths.back(), seconds) : std::nullopt;
        for(const std::vector<size_t>& run : getSeenRuns(viewer, link.nodes))
        {
            if(run.size() < 2)
                continue;
            std::vector<PointF> part;
            std::vector<float> partLengths;
            for(const size_t i : run)
            {
                part.push_back(points[i]);
                partLengths.push_back(lengths[i]);
            }
            uiPainter::taperedLine(part, std::vector<float>(part.size(), ROAD_PX * perPixel),
                                   tok::withAlpha(color, p.opacity * ROAD_SHARE), scale);
            if(!span || span->to <= partLengths.front() || span->from >= partLengths.back())
                continue;
            // (the lengths of the part start where the part starts on the way)
            const motion::Span inPart{std::max(span->from, partLengths.front()) - partLengths.front(),
                                      std::min(span->to, partLengths.back()) - partLengths.front()};
            for(float& length : partLengths)
                length -= lengths[run.front()];
            const std::vector<PointF> lit = motion::cutPolyline(part, partLengths, inPart);
            if(lit.size() < 2)
                continue;
            // A glow round the pulse, brightest at its head
            const std::vector<float> litLengths = motion::getArcLengths(lit);
            std::vector<float> glowWidths(lit.size()), widths(lit.size());
            for(size_t i = 0; i < lit.size(); i++)
            {
                const float along = litLengths.back() > 0.f ? litLengths[i] / litLengths.back() : 1.f;
                glowWidths[i] = GLOW_PX * perPixel * along;
                widths[i] = PULSE_PX * perPixel * along;
            }
            uiPainter::taperedLine(lit, glowWidths, tok::withAlpha(color, p.opacity * p.pulse * GLOW_SHARE), scale);
            uiPainter::taperedLine(lit, widths, tok::withAlpha(CHOSEN, p.opacity * p.pulse), scale);
        }
    }
    glPopAttrib();
}

} // namespace graphicsMod::farView::workshopChain
