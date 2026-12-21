// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "RoadSegment.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/roadtraffic/RoadTraffic.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "world/GameWorldViewer.h"
#include "nodeObjs/noFlag.h"
#include <boost/test/unit_test.hpp>
#include <vector>

namespace reg = graphicsMod::reg;
namespace roadTraffic = graphicsMod::roadTraffic;

namespace {
/// A road with a bend from a flag near the headquarters, its route and the nodes it passes
struct RoadWorld : WorldWithGCExecution2P
{
    MapPoint flagPt = hqPos + MapPoint(-5, 4);
    std::vector<Direction> route = {Direction::East, Direction::East, Direction::SouthEast, Direction::SouthEast,
                                    Direction::East};
    std::vector<MapPoint> nodes;
    RoadSegment* road = nullptr;

    RoadWorld()
    {
        reg::resetToDefaults();
        nodes.push_back(flagPt);
        for(const Direction dir : route)
            nodes.push_back(world.getNeighbour(nodes.back(), dir));
        SetFlag(flagPt);
        SetFlag(nodes.back());
        BuildRoad(flagPt, false, route);
        auto* flag = world.getSpecObj<noFlag>(flagPt);
        BOOST_TEST_REQUIRE(flag);
        road = flag->getRoute(Direction::East);
        BOOST_TEST_REQUIRE(road);
    }
    ~RoadWorld() { reg::resetToDefaults(); }
};

RoadDir roadDirOf(const Direction dir)
{
    BOOST_TEST_REQUIRE((dir == Direction::East || dir == Direction::SouthEast || dir == Direction::SouthWest));
    return RoadDir(static_cast<unsigned>(dir) - 3u);
}
} // namespace

BOOST_AUTO_TEST_SUITE(RoadTrafficWorldSuite)

BOOST_FIXTURE_TEST_CASE(EveryPieceFindsItsRoad, RoadWorld)
{
    for(unsigned i = 0; i < route.size(); i++)
        BOOST_TEST(roadTraffic::findRoad(world, nodes[i], roadDirOf(route[i])) == road);
    // Beside the road there is none
    BOOST_TEST(!roadTraffic::findRoad(world, flagPt + MapPoint(0, 4), RoadDir::East));
}

BOOST_FIXTURE_TEST_CASE(DonkeyRoadsWeighMore, RoadWorld)
{
    const GameWorldViewer viewer(0, world);
    const roadTraffic::RoadLoad before = roadTraffic::getLoad(viewer, *road);
    BOOST_TEST(!before.isDonkeyRoad);
    road->upgradeDonkeyRoad();
    const roadTraffic::RoadLoad after = roadTraffic::getLoad(viewer, *road);
    BOOST_TEST(after.isDonkeyRoad);
    BOOST_TEST(roadTraffic::getWeight(after) > roadTraffic::getWeight(before));
}

BOOST_FIXTURE_TEST_CASE(OffLightsEveryPieceFully, RoadWorld)
{
    const GameWorldViewer viewer(0, world);
    // Off: the full light, as without the traffic
    reg::set(reg::Key::map_look_traffic, 0);
    {
        roadTraffic::FrameLights lights(viewer);
        for(unsigned i = 0; i < route.size(); i++)
            BOOST_TEST(lights.getShare(nodes[i], roadDirOf(route[i])) == 1.f);
    }
    // On: the new road carries nothing yet, all of its pieces get the light of the quiet roads
    reg::set(reg::Key::map_look_traffic, 2);
    roadTraffic::FrameLights lights(viewer);
    const float quiet = roadTraffic::getLightShare(2, 0.f);
    for(unsigned i = 0; i < route.size(); i++)
        BOOST_TEST(lights.getShare(nodes[i], roadDirOf(route[i])) == quiet);
}

BOOST_AUTO_TEST_SUITE_END()
