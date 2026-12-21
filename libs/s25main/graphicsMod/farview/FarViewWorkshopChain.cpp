// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewWorkshopChain.h"
#include "BuildingRegister.h"
#include "EventManager.h"
#include "GamePlayer.h"
#include "RoadSegment.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobUsual.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewBlueprint.h"
#include "graphicsMod/farview/FarViewChainFlow.h"
#include "graphicsMod/farview/FarViewEconomy.h"
#include "graphicsMod/farview/FarViewGoods.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "helpers/EnumRange.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "nodeObjs/noFlag.h"
#include "gameTypes/GO_Type.h"
#include <algorithm>
#include <limits>
#include <list>
#include <set>

namespace graphicsMod::farView::workshopChain {

namespace {
    /// Game frames between two searches of the links (a second at the normal speed)
    constexpr unsigned SEARCH_PERIOD_GF = 20;
    /// At most this many links to consumers: a farm feeds four types of them
    constexpr size_t MAX_CONSUMERS = 6;
    /// At most this many links in the chain each way: a type built often reaches half the economy over a few links
    constexpr size_t MAX_LINKS = 160;
    /// Depth of the chain of the goods and roads view in which a building needs a good straight on
    constexpr goods::Depth DIRECT{0, 1};

    struct State
    {
        /// The links found last, for the world, the player, the game frame period, the types and the links set
        const GameWorldBase* world = nullptr;
        unsigned player = 0;
        unsigned period = 0;
        std::vector<BuildingType> types;
        std::pair<unsigned, unsigned> numLinks;
        std::vector<Link> links;
        /// The nodes of the partners of the links
        std::set<MapPoint, MapPointLess> partners;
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
} // namespace

Params getParams()
{
    return Params{static_cast<float>(reg::value(reg::Key::far_view_workshop_chain_percent)) / 100.f,
                  static_cast<float>(reg::value(reg::Key::far_view_workshop_chain_pulse_percent)) / 100.f,
                  static_cast<float>(std::max(1, reg::value(reg::Key::far_view_workshop_chain_period_s))),
                  static_cast<unsigned>(reg::value(reg::Key::far_view_workshop_chain_supply_links)),
                  static_cast<unsigned>(reg::value(reg::Key::far_view_workshop_chain_consumer_links))};
}

std::vector<BuildingType> getChainTypes()
{
    if(getParams().opacity <= 0.f)
        return {};
    return getChosenWorkshops();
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

std::vector<Link> getChainLinks(const GameWorldBase& world, const GamePlayer& player,
                                const std::vector<BuildingType>& types, const unsigned supplyLinks,
                                const unsigned consumerLinks, const size_t maxConsumers, const size_t maxLinks)
{
    const BuildingRegister& buildings = player.getBuildingRegister();
    std::vector<Link> links;
    // Link by link away from the workshops of the types, back to the suppliers or on to the consumers
    const auto follow = [&](const bool isSupply, const unsigned numLinks) {
        const size_t first = links.size();
        std::vector<const nobUsual*> stage;
        for(const BuildingType type : types)
        {
            const std::list<nobUsual*>& ofType = buildings.getBuildings(type);
            stage.insert(stage.end(), ofType.begin(), ofType.end());
        }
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

std::map<const RoadSegment*, float> getRoads(const GameWorldBase& world, const std::vector<Link>& links)
{
    std::map<const RoadSegment*, float> roads;
    for(const Link& link : links)
    {
        const float share = goods::getLinkShare(static_cast<int>(link.stage));
        // (each road of the way starts at a flag on it, the roads into the buildings at both ends too)
        for(size_t i = 0; i + 1 < link.nodes.size(); i++)
        {
            for(const Direction dir : helpers::EnumRange<Direction>{})
            {
                if(world.getNeighbour(link.nodes[i], dir) != link.nodes[i + 1])
                    continue;
                const RoadSegment* road = nullptr;
                if(const auto* flag = world.getSpecObj<noFlag>(link.nodes[i]))
                    road = flag->getRoute(dir);
                else if(const auto* flag = world.getSpecObj<noFlag>(link.nodes[i + 1]))
                    road = flag->getRoute(dir + 3u);
                if(road)
                    roads[road] = std::max(roads[road], share);
                break;
            }
        }
    }
    return roads;
}

void update(const GameWorldViewer& viewer)
{
    State& s = state();
    const GameWorldBase& world = viewer.getWorld();
    const std::vector<BuildingType> types = showsEconomyPlan() ? getChainTypes() : std::vector<BuildingType>{};
    if(types.empty())
    {
        if(!s.types.empty())
        {
            s = State{};
            blueprint::setChainRoads(world, {});
        }
        return;
    }
    const Params p = getParams();
    const unsigned period = world.getEvMgr().getCurrentGF() / SEARCH_PERIOD_GF;
    const std::pair<unsigned, unsigned> numLinks(p.supplyLinks, p.consumerLinks);
    if(s.world == &world && s.player == viewer.getPlayerId() && s.period == period && s.types == types
       && s.numLinks == numLinks)
        return;
    s.world = &world;
    s.player = viewer.getPlayerId();
    s.period = period;
    s.types = types;
    s.numLinks = numLinks;
    s.links =
      getChainLinks(world, world.getPlayer(s.player), types, p.supplyLinks, p.consumerLinks, MAX_CONSUMERS, MAX_LINKS);
    s.partners.clear();
    for(const Link& link : s.links)
        s.partners.insert(link.isSupply ? link.nodes.front() : link.nodes.back());
    blueprint::setChainRoads(world, getRoads(world, s.links));
}

bool isPartner(const MapPoint pt)
{
    return state().partners.count(pt) > 0;
}

void draw(const frame::FrameContext& context)
{
    const State& s = state();
    if(s.links.empty() || !showsEconomyPlan())
        return;
    const Params p = getParams();
    std::vector<chainFlow::Flow> flows;
    flows.reserve(s.links.size());
    for(const Link& link : s.links)
        flows.push_back(chainFlow::Flow{link.nodes, link.isSupply,
                                        p.opacity * p.pulse * goods::getLinkShare(static_cast<int>(link.stage))});
    chainFlow::draw(context, flows, p.period);
}

} // namespace graphicsMod::farView::workshopChain
