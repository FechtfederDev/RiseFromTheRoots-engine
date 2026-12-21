// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "RoadSegment.h"
#include "buildings/nobUsual.h"
#include "factories/BuildingFactory.h"
#include "graphicsMod/farview/FarViewThreads.h"
#include "graphicsMod/farview/FarViewWorkshopChain.h"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include "nodeObjs/noFlag.h"
#include <boost/test/unit_test.hpp>
#include <array>
#include <map>
#include <optional>
#include <vector>

namespace chain = graphicsMod::farView::workshopChain;

namespace {
/// Two players, the workshops five nodes east and west of the headquarters of the first
using ChainFixture = WorldFixture<CreateEmptyWorld, 2, 40, 40>;

constexpr unsigned VIEWER = 0;
constexpr size_t MAX_CONSUMERS = 6;

/// A workshop dx nodes east of the headquarters with a road along the row of the flags to the flag of the building
/// toDx nodes east of it (the headquarters at 0), all in the land of the headquarters (radius 9)
nobUsual& buildConnected(ChainFixture& fixture, const BuildingType type, const int dx, const int toDx = 0)
{
    GameWorld& world = fixture.world;
    const MapPoint hq = world.getPlayer(VIEWER).getHQPos();
    const MapPoint pt(static_cast<MapCoord>(hq.x + dx), hq.y);
    auto* building = dynamic_cast<nobUsual*>(BuildingFactory::createBuilding(world, type, pt, VIEWER, Nation::Romans));
    BOOST_TEST_REQUIRE(building);
    world.BuildRoad(VIEWER, false, world.getNeighbour(pt, Direction::SouthEast),
                    std::vector<Direction>(std::abs(dx - toDx), dx > toDx ? Direction::West : Direction::East));
    BOOST_TEST_REQUIRE(building->getFlag()->getRoute(dx > toDx ? Direction::West : Direction::East));
    return *building;
}

/// The link of the good to (supply) or from the workshop at pt, if any
std::optional<chain::Link> findLink(const std::vector<chain::Link>& links, const bool isSupply, const GoodType good,
                                    const MapPoint pt)
{
    for(const chain::Link& link : links)
    {
        if(link.isSupply == isSupply && link.good == good && (isSupply ? link.nodes.back() : link.nodes.front()) == pt)
            return link;
    }
    return std::nullopt;
}

/// Each node of the link follows the one before it on the map
bool isContinuous(const GameWorldBase& world, const chain::Link& link)
{
    for(size_t i = 1; i < link.nodes.size(); i++)
    {
        if(world.calcDistance(link.nodes[i - 1], link.nodes[i]) != 1)
            return false;
    }
    return true;
}
} // namespace

BOOST_AUTO_TEST_SUITE(FarViewWorkshopChainWorldSuite)

BOOST_FIXTURE_TEST_CASE(ASawmillAloneGetsItsWoodFromTheStoreAndDeliversToIt, ChainFixture)
{
    addStartResources();
    const nobUsual& sawmill = buildConnected(*this, BuildingType::Sawmill, 5);
    const MapPoint hq = world.getPlayer(VIEWER).getHQPos();
    const std::vector<chain::Link> links = chain::getLinks(world, world.getPlayer(VIEWER), sawmill, MAX_CONSUMERS);
    BOOST_TEST_REQUIRE(links.size() == 2u);
    BOOST_TEST(links[0].isSupply);
    BOOST_TEST((links[0].good == GoodType::Wood));
    BOOST_TEST((links[0].nodes.front() == hq));
    BOOST_TEST((links[0].nodes.back() == sawmill.getPos()));
    BOOST_TEST(isContinuous(world, links[0]));
    BOOST_TEST(!links[1].isSupply);
    BOOST_TEST((links[1].good == GoodType::Boards));
    BOOST_TEST((links[1].nodes.front() == sawmill.getPos()));
    BOOST_TEST((links[1].nodes.back() == hq));
    BOOST_TEST(isContinuous(world, links[1]));
}

BOOST_FIXTURE_TEST_CASE(AWoodcutterSuppliesTheSawmillBeforeTheStore, ChainFixture)
{
    addStartResources();
    const nobUsual& sawmill = buildConnected(*this, BuildingType::Sawmill, 5);
    const nobUsual& woodcutter = buildConnected(*this, BuildingType::Woodcutter, -5);
    const std::vector<chain::Link> links = chain::getLinks(world, world.getPlayer(VIEWER), sawmill, MAX_CONSUMERS);
    BOOST_TEST_REQUIRE(!links.empty());
    BOOST_TEST(links[0].isSupply);
    BOOST_TEST((links[0].nodes.front() == woodcutter.getPos()));
    BOOST_TEST((links[0].nodes.back() == sawmill.getPos()));
    BOOST_TEST(isContinuous(world, links[0]));
    // The woodcutter delivers to the sawmill
    const std::vector<chain::Link> fromWoodcutter =
      chain::getLinks(world, world.getPlayer(VIEWER), woodcutter, MAX_CONSUMERS);
    BOOST_TEST_REQUIRE(fromWoodcutter.size() == 1u);
    BOOST_TEST(!fromWoodcutter[0].isSupply);
    BOOST_TEST((fromWoodcutter[0].nodes.back() == sawmill.getPos()));
}

BOOST_FIXTURE_TEST_CASE(AWorkshopWithoutRoadsHasNoLinks, ChainFixture)
{
    addStartResources();
    const MapPoint pt = world.getPlayer(VIEWER).getHQPos() + MapPoint(5, 0);
    auto* sawmill = dynamic_cast<nobUsual*>(
      BuildingFactory::createBuilding(world, BuildingType::Sawmill, pt, VIEWER, Nation::Romans));
    BOOST_TEST_REQUIRE(sawmill);
    BOOST_TEST(chain::getLinks(world, world.getPlayer(VIEWER), *sawmill, MAX_CONSUMERS).empty());
}

BOOST_FIXTURE_TEST_CASE(AMillGetsItsGrainFromTheFarmAndDeliversItsFlourToTheBakery, ChainFixture)
{
    addStartResources();
    const nobUsual& farm = buildConnected(*this, BuildingType::Farm, -5);
    const nobUsual& mill = buildConnected(*this, BuildingType::Mill, 4);
    const nobUsual& bakery = buildConnected(*this, BuildingType::Bakery, 8, 4);
    const std::vector<chain::Link> links = chain::getLinks(world, world.getPlayer(VIEWER), mill, MAX_CONSUMERS);
    const std::optional<chain::Link> grain = findLink(links, true, GoodType::Grain, mill.getPos());
    BOOST_TEST_REQUIRE(grain.has_value());
    BOOST_TEST((grain->nodes.front() == farm.getPos()));
    BOOST_TEST(isContinuous(world, *grain));
    const std::optional<chain::Link> flour = findLink(links, false, GoodType::Flour, mill.getPos());
    BOOST_TEST_REQUIRE(flour.has_value());
    BOOST_TEST((flour->nodes.back() == bakery.getPos()));
    BOOST_TEST(isContinuous(world, *flour));
}

BOOST_FIXTURE_TEST_CASE(TheChainOfATypeHoldsTheLinksOfAllItsWorkshops, ChainFixture)
{
    addStartResources();
    const nobUsual& west = buildConnected(*this, BuildingType::Sawmill, -5);
    const nobUsual& east = buildConnected(*this, BuildingType::Sawmill, 5);
    const std::vector<chain::Link> links =
      chain::getChainLinks(world, world.getPlayer(VIEWER), {BuildingType::Sawmill}, 1, 1, MAX_CONSUMERS, 100);
    for(const nobUsual* sawmill : {&west, &east})
    {
        BOOST_TEST(findLink(links, true, GoodType::Wood, sawmill->getPos()).has_value());
        BOOST_TEST(findLink(links, false, GoodType::Boards, sawmill->getPos()).has_value());
    }
    for(const chain::Link& link : links)
        BOOST_TEST(link.stage == 1u);
}

BOOST_FIXTURE_TEST_CASE(TheChainReachesAsManyLinksBackAndOnAsSet, ChainFixture)
{
    addStartResources();
    const nobUsual& farm = buildConnected(*this, BuildingType::Farm, -5);
    const nobUsual& mill = buildConnected(*this, BuildingType::Mill, 4);
    const nobUsual& bakery = buildConnected(*this, BuildingType::Bakery, 8, 4);
    const GamePlayer& player = world.getPlayer(VIEWER);
    // Back from the bakery: the mill, then the farm supplying the mill
    std::vector<chain::Link> links =
      chain::getChainLinks(world, player, {BuildingType::Bakery}, 2, 0, MAX_CONSUMERS, 100);
    const std::optional<chain::Link> flour = findLink(links, true, GoodType::Flour, bakery.getPos());
    BOOST_TEST_REQUIRE(flour.has_value());
    BOOST_TEST(flour->stage == 1u);
    const std::optional<chain::Link> grain = findLink(links, true, GoodType::Grain, mill.getPos());
    BOOST_TEST_REQUIRE(grain.has_value());
    BOOST_TEST(grain->stage == 2u);
    BOOST_TEST((grain->nodes.front() == farm.getPos()));
    for(const chain::Link& link : links)
        BOOST_TEST(link.isSupply);
    // One link back only: no farm
    links = chain::getChainLinks(world, player, {BuildingType::Bakery}, 1, 0, MAX_CONSUMERS, 100);
    BOOST_TEST(findLink(links, true, GoodType::Flour, bakery.getPos()).has_value());
    BOOST_TEST(!findLink(links, true, GoodType::Grain, mill.getPos()).has_value());
    // On from the farm: the mill, then the bakery taking its flour
    links = chain::getChainLinks(world, player, {BuildingType::Farm}, 0, 2, MAX_CONSUMERS, 100);
    BOOST_TEST(findLink(links, false, GoodType::Grain, farm.getPos()).has_value());
    const std::optional<chain::Link> toBakery = findLink(links, false, GoodType::Flour, mill.getPos());
    BOOST_TEST_REQUIRE(toBakery.has_value());
    BOOST_TEST(toBakery->stage == 2u);
    // None either way: no links
    BOOST_TEST(chain::getChainLinks(world, player, {BuildingType::Mill}, 0, 0, MAX_CONSUMERS, 100).empty());
}

BOOST_FIXTURE_TEST_CASE(TheChainGoesOnPastATemple, ChainFixture)
{
    addStartResources();
    const nobUsual& winery = buildConnected(*this, BuildingType::Winery, -5);
    const nobUsual& temple = buildConnected(*this, BuildingType::Temple, 4);
    const nobUsual& mint = buildConnected(*this, BuildingType::Mint, 8, 4);
    const std::vector<chain::Link> links =
      chain::getChainLinks(world, world.getPlayer(VIEWER), {BuildingType::Winery}, 0, 2, MAX_CONSUMERS, 100);
    const std::optional<chain::Link> wine = findLink(links, false, GoodType::Wine, winery.getPos());
    BOOST_TEST_REQUIRE(wine.has_value());
    BOOST_TEST((wine->nodes.back() == temple.getPos()));
    // The temple is a workshop as any other: the chain follows it on to the mint taking its gold
    const std::optional<chain::Link> gold = findLink(links, false, GoodType::Gold, temple.getPos());
    BOOST_TEST_REQUIRE(gold.has_value());
    BOOST_TEST(gold->stage == 2u);
    BOOST_TEST((gold->nodes.back() == mint.getPos()));
}

BOOST_FIXTURE_TEST_CASE(TheChainOfTwoTypesHoldsTheLinksOfBoth, ChainFixture)
{
    addStartResources();
    const nobUsual& sawmill = buildConnected(*this, BuildingType::Sawmill, 5);
    const nobUsual& woodcutter = buildConnected(*this, BuildingType::Woodcutter, -5);
    const std::vector<chain::Link> links = chain::getChainLinks(
      world, world.getPlayer(VIEWER), {BuildingType::Sawmill, BuildingType::Woodcutter}, 0, 1, MAX_CONSUMERS, 100);
    BOOST_TEST(findLink(links, false, GoodType::Boards, sawmill.getPos()).has_value());
    BOOST_TEST(findLink(links, false, GoodType::Wood, woodcutter.getPos()).has_value());
}

BOOST_FIXTURE_TEST_CASE(TheRoadsOfTheChainReachIntoTheBuildingsAtBothEnds, ChainFixture)
{
    addStartResources();
    const nobUsual& sawmill = buildConnected(*this, BuildingType::Sawmill, 5);
    const noFlag& hqFlag =
      *world.getSpecObj<noFlag>(world.getNeighbour(world.getPlayer(VIEWER).getHQPos(), Direction::SouthEast));
    const std::vector<chain::Link> links = chain::getLinks(world, world.getPlayer(VIEWER), sawmill, MAX_CONSUMERS);
    BOOST_TEST_REQUIRE(!links.empty());
    const std::map<const RoadSegment*, float> roads = chain::getRoads(world, {links.front()});
    const RoadSegment* along = sawmill.getFlag()->getRoute(Direction::West);
    const std::array<const RoadSegment*, 3> lit = {sawmill.getFlag()->getRoute(Direction::NorthWest), along,
                                                   hqFlag.getRoute(Direction::NorthWest)};
    for(const RoadSegment* road : lit)
    {
        BOOST_TEST_REQUIRE(road);
        BOOST_TEST_REQUIRE(roads.count(road) == 1u);
        BOOST_TEST(roads.at(road) == 1.f);
    }
    BOOST_TEST(roads.size() == 3u);
    // A link further off is lit less
    chain::Link farther = links.front();
    farther.stage = 2;
    BOOST_TEST(chain::getRoads(world, {farther}).at(along) < 1.f);
}

BOOST_FIXTURE_TEST_CASE(AWayIsPlacedNodeByNodeFromAFlagDrawnOnIt, ChainFixture)
{
    addStartResources();
    const nobUsual& sawmill = buildConnected(*this, BuildingType::Sawmill, 5);
    const std::vector<chain::Link> links = chain::getLinks(world, world.getPlayer(VIEWER), sawmill, MAX_CONSUMERS);
    BOOST_TEST_REQUIRE(!links.empty());
    const std::vector<MapPoint>& nodes = links.front().nodes;
    graphicsMod::farView::goods::Threads threads;
    BOOST_TEST(threads.placeWay(world, nodes).empty());
    // The flag of the sawmill drawn somewhere: the way is placed from it as the nodes lie on the map
    const MapPoint flag = sawmill.getFlag()->getPos();
    const PointF drawnAt(1000.f, 500.f);
    threads.addFlag(flag, drawnAt);
    const std::vector<PointF> points = threads.placeWay(world, nodes);
    BOOST_TEST_REQUIRE(points.size() == nodes.size());
    for(size_t i = 0; i < nodes.size(); i++)
    {
        const Position offset = world.getNodePos(nodes[i]) - world.getNodePos(flag);
        BOOST_TEST(points[i].x == drawnAt.x + static_cast<float>(offset.x));
        BOOST_TEST(points[i].y == drawnAt.y + static_cast<float>(offset.y));
    }
    // A new frame: the flags of the one before are gone
    threads.beginFrame();
    BOOST_TEST(threads.placeWay(world, nodes).empty());
}

BOOST_FIXTURE_TEST_CASE(TheChainHoldsAtMostTheLinksGivenEachWay, ChainFixture)
{
    addStartResources();
    buildConnected(*this, BuildingType::Sawmill, -5);
    buildConnected(*this, BuildingType::Sawmill, 5);
    const std::vector<chain::Link> links =
      chain::getChainLinks(world, world.getPlayer(VIEWER), {BuildingType::Sawmill}, 1, 1, MAX_CONSUMERS, 1);
    BOOST_TEST_REQUIRE(links.size() == 2u);
    BOOST_TEST(links[0].isSupply);
    BOOST_TEST(!links[1].isSupply);
}

BOOST_AUTO_TEST_SUITE_END()
