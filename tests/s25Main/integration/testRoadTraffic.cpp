// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "RoadSegment.h"
#include "Ware.h"
#include "buildings/nobHQ.h"
#include "figures/nofCarrier.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewGoods.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewRoadLooks.h"
#include "graphicsMod/farview/FarViewWareTraffic.h"
#include "graphicsMod/roadtraffic/RoadTraffic.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "world/GameWorldViewer.h"
#include "nodeObjs/noFlag.h"
#include <boost/test/unit_test.hpp>
#include <optional>
#include <vector>

namespace reg = graphicsMod::reg;
namespace roadTraffic = graphicsMod::roadTraffic;
namespace farView = graphicsMod::farView;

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

/// A building site with a road from its flag to that of the headquarters, which brings its boards and stones
struct SiteWorld : WorldWithGCExecution2P
{
    MapPoint sitePt = world.makeMapPoint(hqPos + Position(5, 0));
    MapPoint siteFlag = world.getNeighbour(sitePt, Direction::SouthEast);
    std::vector<Direction> route = std::vector<Direction>(5, Direction::West);
    std::vector<MapPoint> nodes;
    RoadSegment* road = nullptr;

    SiteWorld()
    {
        reg::resetToDefaults();
        nobHQ& hq = *world.getPlayer(curPlayer).getHQ();
        hq.addToInventory(hq.getStartInventory(StartWares::VLow), true);
        SetBuildingSite(sitePt, BuildingType::Woodcutter);
        BuildRoad(siteFlag, false, route);
        nodes.push_back(siteFlag);
        for(const Direction dir : route)
            nodes.push_back(world.getNeighbour(nodes.back(), dir));
        auto* flag = world.getSpecObj<noFlag>(siteFlag);
        BOOST_TEST_REQUIRE(flag);
        road = flag->getRoute(route.front());
        BOOST_TEST_REQUIRE(road);
    }
    ~SiteWorld() { reg::resetToDefaults(); }
};

/// Game frames after which the smoothed weight of a road is that of its traffic (many times the time constant of the
/// smoothing)
constexpr unsigned SETTLED_GFS = 3000;
const auto WEIGHT_TOLERANCE = boost::test_tools::tolerance(1e-3f);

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

BOOST_FIXTURE_TEST_CASE(TheWeightOfARoadIsKnownWhateverTheStage, RoadWorld)
{
    const GameWorldViewer viewer(0, world);
    reg::set(reg::Key::map_look_traffic, 0);
    road->upgradeDonkeyRoad();
    // (long after, the smoothed weight is that of the traffic now)
    RTTR_SKIP_GFS(SETTLED_GFS);
    roadTraffic::FrameLights lights(viewer);
    const float weight = roadTraffic::getWeight(roadTraffic::getLoad(viewer, *road));
    BOOST_TEST(weight > 0.f);
    BOOST_TEST(lights.getWeight(flagPt, roadDirOf(route.front())) == weight, WEIGHT_TOLERANCE);
    // All pieces of the road have its weight, the light of the stage stays the full one
    for(unsigned i = 0; i < route.size(); i++)
    {
        BOOST_TEST(lights.getWeight(nodes[i], roadDirOf(route[i])) == lights.getWeight(flagPt, roadDirOf(route[0])));
        BOOST_TEST(lights.getShare(nodes[i], roadDirOf(route[i])) == 1.f);
    }
    BOOST_TEST(lights.getWeight(flagPt + MapPoint(0, 4), RoadDir::East) == 0.f);
}

BOOST_FIXTURE_TEST_CASE(TheWholeNetworkShowsTheUseOfItsRoads, RoadWorld)
{
    const GameWorldViewer viewer(0, world);
    reg::set(reg::Key::ui_theme, 1); // The views need the new interface
    reg::set(reg::Key::far_view, 1);
    farView::setSitesShown(true);
    farView::set(farView::View::Economy);
    farView::goods::resetChoice();
    BOOST_TEST_REQUIRE(farView::showsEconomyPlan());
    const farView::roads::Params params = farView::roads::getParams();
    const RoadDir firstDir = roadDirOf(route.front());
    const auto lookNow = [&] {
        farView::roads::FrameLooks looks(viewer);
        return looks.getLook(flagPt, firstDir);
    };
    const auto expectedNow = [&] {
        return farView::roads::getNetworkLook(params, roadTraffic::getWeight(roadTraffic::getLoad(viewer, *road)));
    };
    // (the smoothed weights are kept by the id of the road, also those weighed in the test before)
    RTTR_SKIP_GFS(2 * SETTLED_GFS);
    const farView::roads::Look plain = lookNow();
    BOOST_TEST(plain.light == expectedNow().light, WEIGHT_TOLERANCE);
    BOOST_TEST(plain.width == expectedNow().width, WEIGHT_TOLERANCE);
    BOOST_TEST(plain.light >= params.quietLight);
    // A donkey makes the road busier: brighter and wider
    road->upgradeDonkeyRoad();
    RTTR_SKIP_GFS(SETTLED_GFS);
    const farView::roads::Look busier = lookNow();
    BOOST_TEST(busier.light == expectedNow().light, WEIGHT_TOLERANCE);
    BOOST_TEST(busier.light > plain.light);
    BOOST_TEST(busier.width > plain.width);
    // A chosen good shows the gold of its chain only: the new road is in none
    reg::set(reg::Key::far_view_goods, 5);
    const farView::roads::Look chain = lookNow();
    BOOST_TEST(chain.light == 0.f);
    BOOST_TEST(chain.width == 1.f);
    // Beyond the own land no road is lit
    farView::goods::resetChoice();
    {
        const GameWorldViewer other(1, world);
        farView::roads::FrameLooks looks(other);
        BOOST_TEST(looks.getLook(flagPt, firstDir).light == 0.f);
    }
    farView::setSitesShown(false);
    farView::set(farView::View::Off);
    reg::set(reg::Key::ui_theme, reg::entry(reg::Key::ui_theme).defaultValue);
}

BOOST_FIXTURE_TEST_CASE(TheChainShowsTheTrafficOfTheChosenGoodsOnItsRoads, SiteWorld)
{
    namespace wareTraffic = farView::wareTraffic;
    const std::vector<GoodType> boards = {GoodType::Boards};
    const std::vector<GoodType> bread = {GoodType::Bread};
    // The road to the site and one that is gone
    const std::vector<wareTraffic::RoadStart> roads = {{siteFlag, route.front()},
                                                       {siteFlag + MapPoint(0, 6), Direction::East}};
    wareTraffic::History history;
    std::optional<wareTraffic::FrameShares> shares;
    const auto weigh = [&](const std::vector<GoodType>& goods) { shares.emplace(world, goods, roads, history); };
    weigh(boards);
    // Just after the choice nothing is known of the traffic
    BOOST_TEST(shares->getCertainty() == 0.f);
    BOOST_TEST(shares->getShare(0) == 0.f);
    // The carrier brings the boards over the road: it is the busiest of the chain, the gone one carries nothing
    const auto isBusiest = [&] {
        weigh(boards);
        return shares->getShare(0) == 1.f;
    };
    RTTR_EXEC_TILL(3000, isBusiest());
    BOOST_TEST(shares->getShare(1) == 0.f);
    BOOST_TEST(shares->getCertainty() > 0.f);
    BOOST_TEST(shares->getCertainty() < 1.f);
    // It carries no bread: another choice starts anew, and no road of its chain carries anything
    BOOST_TEST(wareTraffic::getNumCarrying(*road, bread) == 0u);
    weigh(bread);
    BOOST_TEST(shares->getCertainty() == 0.f);
    RTTR_SKIP_GFS(100);
    weigh(bread);
    BOOST_TEST(shares->getShare(0) == 0.f);
    BOOST_TEST(shares->getCertainty() > 0.f);
}

BOOST_FIXTURE_TEST_CASE(ACarrierCountsWithTheGoodHeCarries, SiteWorld)
{
    RTTR_EXEC_TILL(3000, road->getCarrier(0) && road->getCarrier(0)->getCarriedWare());
    const GoodType carried = road->getCarrier(0)->getCarriedWare()->type;
    BOOST_TEST(farView::wareTraffic::getNumCarrying(*road, {carried}) == 1u);
    BOOST_TEST(farView::wareTraffic::getNumCarrying(*road, {GoodType::Bread, carried}) == 1u);
    BOOST_TEST(farView::wareTraffic::getNumCarrying(*road, {GoodType::Bread}) == 0u);
    BOOST_TEST(farView::wareTraffic::getNumCarrying(*road, {}) == 0u);
}

BOOST_AUTO_TEST_SUITE_END()
