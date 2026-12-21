// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "RoadSegment.h"
#include "graphicsMod/farview/FarViewBlueprint.h"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include "nodeObjs/noFlag.h"
#include <boost/test/unit_test.hpp>
#include <set>
#include <vector>

namespace blueprint = graphicsMod::farView::blueprint;

namespace {
using NetworkFixture = WorldFixture<CreateEmptyWorld, 2, 40, 40>;

/// The length of a road east from the flag of the headquarters
constexpr unsigned ROAD_LENGTH = 4;

/// A road of the player east from the flag of its headquarters
const RoadSegment& buildRoad(NetworkFixture& fixture, const unsigned playerId)
{
    GameWorld& world = fixture.world;
    const MapPoint flagPt = world.getNeighbour(world.getPlayer(playerId).getHQPos(), Direction::SouthEast);
    world.BuildRoad(playerId, false, flagPt, std::vector<Direction>(ROAD_LENGTH, Direction::East));
    const RoadSegment* road = world.getSpecObj<noFlag>(flagPt)->getRoute(Direction::East);
    BOOST_TEST_REQUIRE(road);
    return *road;
}
} // namespace

BOOST_AUTO_TEST_SUITE(FarViewGoodsNetworkSuite)

BOOST_FIXTURE_TEST_CASE(TheNetworkHoldsAllRoadsOfThePlayerAndNoneOfOthers, NetworkFixture)
{
    const RoadSegment& own = buildRoad(*this, 0);
    const RoadSegment& other = buildRoad(*this, 1);
    const std::set<const RoadSegment*> network = blueprint::getNetwork(world, 0);
    BOOST_TEST(network.count(&own) == 1u);
    BOOST_TEST(network.count(&other) == 0u);
    // The road from the flag into the headquarters is part of it
    const MapPoint hqFlag = world.getNeighbour(world.getPlayer(0).getHQPos(), Direction::SouthEast);
    const RoadSegment* intoHq = world.getSpecObj<noFlag>(hqFlag)->getRoute(Direction::NorthWest);
    BOOST_TEST_REQUIRE(intoHq);
    BOOST_TEST(network.count(intoHq) == 1u);
    // The flag at the end of the road has no other roads: just the two
    BOOST_TEST(network.size() == 2u);
}

BOOST_FIXTURE_TEST_CASE(APlayerWithoutRoadsHasOnlyTheOneIntoItsHeadquarters, NetworkFixture)
{
    buildRoad(*this, 1);
    const std::set<const RoadSegment*> network = blueprint::getNetwork(world, 0);
    BOOST_TEST(network.size() == 1u);
}

BOOST_AUTO_TEST_SUITE_END()
