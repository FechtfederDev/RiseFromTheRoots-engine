// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "buildings/nobUsual.h"
#include "factories/BuildingFactory.h"
#include "graphicsMod/farview/FarViewWorkshopChain.h"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include <boost/test/unit_test.hpp>
#include <vector>

namespace chain = graphicsMod::farView::workshopChain;

namespace {
/// Two players, the workshops five nodes east and west of the headquarters of the first
using ChainFixture = WorldFixture<CreateEmptyWorld, 2, 40, 40>;

constexpr unsigned VIEWER = 0;
constexpr size_t MAX_CONSUMERS = 6;

nobUsual& buildConnected(ChainFixture& fixture, const BuildingType type, const int dx)
{
    GameWorld& world = fixture.world;
    const MapPoint hq = world.getPlayer(VIEWER).getHQPos();
    const MapPoint pt(static_cast<MapCoord>(hq.x + dx), hq.y);
    auto* building = dynamic_cast<nobUsual*>(BuildingFactory::createBuilding(world, type, pt, VIEWER, Nation::Romans));
    BOOST_TEST_REQUIRE(building);
    world.BuildRoad(VIEWER, false, world.getNeighbour(pt, Direction::SouthEast),
                    std::vector<Direction>(std::abs(dx), dx > 0 ? Direction::West : Direction::East));
    return *building;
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

BOOST_AUTO_TEST_SUITE_END()
