// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CaptureChronicle.h"
#include "GamePlayer.h"
#include "helpers/EnumRange.h"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include "gameTypes/MapNode.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>

namespace {
using EmptyWorldFixture2P = WorldFixture<CreateEmptyWorld, 2>;

const capture::ChronicleSnapshot::Building* findBuilding(const capture::ChronicleSnapshot& snapshot, MapPoint pt)
{
    const auto it = std::find_if(snapshot.buildings.begin(), snapshot.buildings.end(),
                                 [pt](const auto& building) { return building.pos == pt; });
    return it == snapshot.buildings.end() ? nullptr : &*it;
}

bool contains(const std::vector<MapPoint>& points, MapPoint pt)
{
    return std::find(points.begin(), points.end(), pt) != points.end();
}
} // namespace

BOOST_AUTO_TEST_SUITE(CaptureChronicleSuite)

BOOST_FIXTURE_TEST_CASE(SnapshotHasTheSettlementOfThePlayer, EmptyWorldFixture2P)
{
    const MapPoint hqPos = world.getPlayer(0).getHQPos();
    const MapPoint hqFlag = world.getNeighbour(hqPos, Direction::SouthEast);
    constexpr unsigned ROAD_LENGTH = 4;
    world.BuildRoad(0, false, hqFlag, std::vector<Direction>(ROAD_LENGTH, Direction::East));
    MapPoint roadEnd = hqFlag;
    for(unsigned i = 0; i < ROAD_LENGTH; i++)
        roadEnd = world.getNeighbour(roadEnd, Direction::East);
    const MapPoint sitePos = world.getNeighbour(roadEnd, Direction::NorthWest);
    world.SetBuildingSite(BuildingType::Woodcutter, sitePos, 0);

    const capture::ChronicleSnapshot snapshot = capture::takeChronicleSnapshot(world, 0);

    // The HQ of the other player is not in it
    BOOST_TEST(snapshot.buildings.size() == 2u);
    const auto* hq = findBuilding(snapshot, hqPos);
    BOOST_TEST_REQUIRE(hq);
    BOOST_TEST((hq->type == BuildingType::Headquarters));
    BOOST_TEST(!hq->isSite);
    const auto* site = findBuilding(snapshot, sitePos);
    BOOST_TEST_REQUIRE(site);
    BOOST_TEST((site->type == BuildingType::Woodcutter));
    BOOST_TEST(site->isSite);

    BOOST_TEST(snapshot.flags.size() == 2u);
    BOOST_TEST(contains(snapshot.flags, hqFlag));
    BOOST_TEST(contains(snapshot.flags, roadEnd));

    // The road between the flags with all its points, and the roads to the doors of both buildings
    BOOST_TEST_REQUIRE(snapshot.roads.size() == 3u);
    const auto road = std::find_if(snapshot.roads.begin(), snapshot.roads.end(),
                                   [](const auto& points) { return points.size() == ROAD_LENGTH + 1u; });
    BOOST_TEST_REQUIRE((road != snapshot.roads.end()));
    BOOST_TEST((road->front() == hqFlag || road->back() == hqFlag));
    BOOST_TEST((road->front() == roadEnd || road->back() == roadEnd));
    for(unsigned i = 1; i < road->size(); i++)
        BOOST_TEST(world.calcDistance((*road)[i - 1], (*road)[i]) == 1u);

    // Border nodes are owned by the player and have a neighbour that is not
    BOOST_TEST_REQUIRE(!snapshot.border.empty());
    for(const MapPoint pt : snapshot.border)
    {
        BOOST_TEST(world.getNode(pt).owner == 1u);
        bool hasOtherNeighbour = false;
        for(const auto dir : helpers::EnumRange<Direction>{})
            hasOtherNeighbour |= world.getNeighbourNode(pt, dir).owner != 1u;
        BOOST_TEST(hasOtherNeighbour);
    }
    BOOST_TEST(!contains(snapshot.border, hqPos));
}

BOOST_AUTO_TEST_SUITE_END()
