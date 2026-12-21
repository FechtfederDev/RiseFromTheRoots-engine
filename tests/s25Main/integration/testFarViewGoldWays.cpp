// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "RoadSegment.h"
#include "buildings/nobUsual.h"
#include "factories/BuildingFactory.h"
#include "figures/nofCarrier.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewBlueprint.h"
#include "graphicsMod/farview/FarViewChain.h"
#include "graphicsMod/farview/FarViewEconomy.h"
#include "graphicsMod/farview/FarViewGoods.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewRoadLooks.h"
#include "graphicsMod/farview/FarViewThreads.h"
#include "graphicsMod/farview/FarViewWareTraffic.h"
#include "helpers/containerUtils.h"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include "worldFixtures/terrainHelpers.h"
#include "world/GameWorldViewer.h"
#include "nodeObjs/noFlag.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <cstdlib>
#include <vector>

namespace farView = graphicsMod::farView;
namespace blueprint = graphicsMod::farView::blueprint;
namespace reg = graphicsMod::reg;
using farView::chain::Tab;

namespace {
/// Two players, the workshops east and west of the headquarters of the first in its land (radius 9), the economy view
/// shown as a plan with nothing chosen
struct GoldWaysFixture : WorldFixture<CreateEmptyWorld, 2, 40, 40>
{
    GoldWaysFixture()
    {
        reg::resetToDefaults();
        farView::chain::reset();
        reg::set(reg::Key::ui_theme, 1); // The views need the new interface
        reg::set(reg::Key::far_view_sites, 1);
        reg::set(reg::Key::far_view_mode, static_cast<int>(farView::View::Economy));
        addStartResources();
    }
    ~GoldWaysFixture()
    {
        farView::chain::reset();
        reg::resetToDefaults();
    }

    MapPoint getHQ() const { return world.getPlayer(VIEWER).getHQPos(); }

    /// A workshop dx nodes east of the headquarters with a road along the row of the flags to the flag of the building
    /// toDx nodes east of it (the headquarters at 0)
    const nobUsual& build(const BuildingType type, const int dx, const int toDx = 0)
    {
        const MapPoint pt(static_cast<MapCoord>(getHQ().x + dx), getHQ().y);
        auto* building =
          dynamic_cast<nobUsual*>(BuildingFactory::createBuilding(world, type, pt, VIEWER, Nation::Romans));
        BOOST_TEST_REQUIRE(building);
        const Direction dir = dx > toDx ? Direction::West : Direction::East;
        world.BuildRoad(VIEWER, false, building->getFlagPos(), std::vector<Direction>(std::abs(dx - toDx), dir));
        BOOST_TEST_REQUIRE(building->getFlag()->getRoute(dir));
        return *building;
    }

    /// The flag of a workshop NUM_WATER_PIECES nodes of water east of the flag of the headquarters and a piece of land
    /// before and after them: land, the waterway between the flags from and to, land again
    struct Crossing
    {
        MapPoint workshop, from, to;
    };
    Crossing buildAcrossWater(const BuildingType type)
    {
        const MapPoint hqFlag = world.getNeighbour(getHQ(), Direction::SouthEast);
        const auto getEast = [&hqFlag](const int dx) {
            return MapPoint(static_cast<MapCoord>(hqFlag.x + dx), hqFlag.y);
        };
        const Crossing crossing{getEast(NUM_LAND_PIECES * 2 + NUM_WATER_PIECES), getEast(NUM_LAND_PIECES),
                                getEast(NUM_LAND_PIECES + NUM_WATER_PIECES)};
        // Water over and under the row of the flags from the one shore to the other
        const auto water = getWaterTerrain(world.getDescription());
        const MapPoint above = world.getNeighbour(crossing.from, Direction::NorthEast);
        for(int i = 0; i < NUM_WATER_PIECES; i++)
        {
            MapNode& under = world.getNodeWriteable(getEast(NUM_LAND_PIECES + i));
            under.t2 = water;
            if(i > 0)
                under.t1 = water;
            MapNode& over = world.getNodeWriteable(MapPoint(static_cast<MapCoord>(above.x + i), above.y));
            over.t1 = water;
            if(i + 1 < NUM_WATER_PIECES)
                over.t2 = water;
        }
        const MapPoint pt = world.getNeighbour(crossing.workshop, Direction::NorthWest);
        BOOST_TEST_REQUIRE(BuildingFactory::createBuilding(world, type, pt, VIEWER, Nation::Romans));
        world.BuildRoad(VIEWER, false, hqFlag, std::vector<Direction>(NUM_LAND_PIECES, Direction::East));
        world.BuildRoad(VIEWER, true, crossing.from, std::vector<Direction>(NUM_WATER_PIECES, Direction::East));
        world.BuildRoad(VIEWER, false, crossing.to, std::vector<Direction>(NUM_LAND_PIECES, Direction::East));
        const auto* flag = world.getSpecObj<noFlag>(crossing.from);
        BOOST_TEST_REQUIRE(flag);
        const RoadSegment* waterway = flag->getRoute(Direction::East);
        BOOST_TEST_REQUIRE(waterway);
        BOOST_TEST_REQUIRE((waterway->getRoadType() == RoadType::Water));
        return crossing;
    }

    /// The chain with so many links before and after its middle
    static void setDepth(const int links)
    {
        reg::set(reg::Key::far_view_goods_up, links);
        reg::set(reg::Key::far_view_goods_down, links);
    }

    /// The ways of the goods for what is chosen now
    std::vector<blueprint::GoldWay> getWays() const
    {
        const GameWorldViewer viewer(VIEWER, world);
        const blueprint::GoldRoads roads(viewer);
        return blueprint::getGoldWays();
    }

    /// Every piece of every way lies on a road that is lit
    void checkAllLit() const
    {
        const std::vector<blueprint::GoldWay> ways = getWays();
        const GameWorldViewer viewer(VIEWER, world);
        farView::roads::FrameLooks looks(viewer);
        for(const blueprint::GoldWay& way : ways)
        {
            const std::vector<float> lights = looks.getLights(way.nodes);
            BOOST_TEST_REQUIRE(lights.size() + 1u == way.nodes.size());
            for(const float light : lights)
                BOOST_TEST(light > 0.f);
        }
    }

    static constexpr unsigned char VIEWER = 0;
    static constexpr int NUM_LAND_PIECES = 2;
    static constexpr int NUM_WATER_PIECES = 4;
};

/// A way leads from the one flag to the other, as a supply or not
bool hasWay(const std::vector<blueprint::GoldWay>& ways, const bool isSupply, const MapPoint from, const MapPoint to)
{
    return std::any_of(ways.begin(), ways.end(), [&](const blueprint::GoldWay& way) {
        return way.isSupply == isSupply && way.nodes.front() == from && way.nodes.back() == to;
    });
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(FarViewGoldWaysSuite, GoldWaysFixture)

BOOST_AUTO_TEST_CASE(TheGoodsGoFromTheSuppliersOverTheMiddleToTheConsumers)
{
    const MapPoint farm = build(BuildingType::Farm, -5).getFlagPos();
    const MapPoint mill = build(BuildingType::Mill, 4).getFlagPos();
    const MapPoint bakery = build(BuildingType::Bakery, 8, 4).getFlagPos();
    BOOST_TEST(getWays().empty());
    setDepth(1);
    farView::chain::setTab(Tab::Workshops);
    farView::chooseWorkshop(BuildingType::Mill);
    const std::vector<blueprint::GoldWay> ways = getWays();
    BOOST_TEST(hasWay(ways, true, farm, mill));
    BOOST_TEST(hasWay(ways, false, mill, bakery));
    for(const blueprint::GoldWay& way : ways)
    {
        for(size_t i = 1; i < way.nodes.size(); i++)
            BOOST_TEST(world.calcDistance(way.nodes[i - 1], way.nodes[i]) == 1u);
    }
}

BOOST_AUTO_TEST_CASE(TheFlowStaysOnLitRoadsInBothTabsFromTheChoiceOn)
{
    build(BuildingType::Woodcutter, -8, -4);
    build(BuildingType::Sawmill, -4);
    build(BuildingType::Sawmill, 4);
    build(BuildingType::Shipyard, 8, 4);
    for(const Tab tab : {Tab::Goods, Tab::Workshops})
    {
        farView::chain::setTab(tab);
        if(tab == Tab::Goods)
            farView::goods::toggleGood(GoodType::Boards);
        else
            farView::chooseWorkshop(BuildingType::Sawmill);
        for(int links = 0; links <= 2; links++)
        {
            setDepth(links);
            // Just chosen, the traffic of the goods is not known yet
            checkAllLit();
        }
        BOOST_TEST(!getWays().empty());
        // ...and once it is known which roads carry the goods and which ones are quiet
        for(unsigned i = 0; i < 20; i++)
        {
            RTTR_SKIP_GFS(50);
            checkAllLit();
        }
    }
}

BOOST_AUTO_TEST_CASE(TheGoodsCrossTheWaterInOneWayLitAllAlong)
{
    const Crossing crossing = buildAcrossWater(BuildingType::Sawmill);
    build(BuildingType::Woodcutter, -5);
    const MapPoint hqFlag = world.getNeighbour(getHQ(), Direction::SouthEast);
    // Nothing chosen: the waterway is lit with the whole network
    {
        const GameWorldViewer viewer(VIEWER, world);
        farView::roads::FrameLooks looks(viewer);
        BOOST_TEST(looks.hasWaterways());
        const MapPoint onWater = world.getNeighbour(crossing.from, Direction::East);
        BOOST_TEST(looks.getLook(crossing.from, RoadDir::East).light > 0.f);
        BOOST_TEST(looks.getLook(onWater, RoadDir::East).light > 0.f);
    }
    setDepth(1);
    for(const Tab tab : {Tab::Goods, Tab::Workshops})
    {
        farView::chain::setTab(tab);
        if(tab == Tab::Goods)
            farView::goods::toggleGood(GoodType::Boards);
        else
            farView::chooseWorkshop(BuildingType::Sawmill);
        checkAllLit();
        const std::vector<blueprint::GoldWay> tabWays = getWays();
        BOOST_TEST(std::any_of(tabWays.begin(), tabWays.end(), [&crossing](const blueprint::GoldWay& entry) {
            return helpers::contains(entry.nodes, crossing.from) && helpers::contains(entry.nodes, crossing.to);
        }));
    }
    // From the sawmill to the store over land, water and land: one way without a gap
    farView::chain::setTab(Tab::Goods);
    const std::vector<blueprint::GoldWay> ways = getWays();
    const auto way = std::find_if(ways.begin(), ways.end(), [&](const blueprint::GoldWay& entry) {
        return entry.nodes.front() == crossing.workshop && entry.nodes.back() == hqFlag;
    });
    BOOST_TEST_REQUIRE((way != ways.end()));
    BOOST_TEST_REQUIRE(way->nodes.size() == static_cast<size_t>(NUM_LAND_PIECES * 2 + NUM_WATER_PIECES + 1));
    for(size_t i = 1; i < way->nodes.size(); i++)
        BOOST_TEST((world.getNeighbour(way->nodes[i - 1], Direction::West) == way->nodes[i]));
}

BOOST_AUTO_TEST_CASE(ABoatCountsAsTheCarrierOfItsWaterway)
{
    const Crossing crossing = buildAcrossWater(BuildingType::Sawmill);
    // The people of the sawmill go round the water, the wood takes the shorter way over it
    std::vector<Direction> detour(2, Direction::NorthEast);
    detour.insert(detour.end(), NUM_LAND_PIECES + NUM_WATER_PIECES, Direction::East);
    detour.insert(detour.end(), 2, Direction::SouthWest);
    const MapPoint hqFlag = world.getNeighbour(getHQ(), Direction::SouthEast);
    world.BuildRoad(VIEWER, false, hqFlag, detour);
    BOOST_TEST_REQUIRE(world.getSpecObj<noFlag>(hqFlag)->getRoute(Direction::NorthEast));
    const RoadSegment* waterway = world.getSpecObj<noFlag>(crossing.from)->getRoute(Direction::East);
    RTTR_EXEC_TILL(6000, farView::wareTraffic::getNumCarrying(*waterway, {GoodType::Wood}) == 1u);
    BOOST_TEST((waterway->getCarrier(0)->getCarrierType() == CarrierType::Boat));
}

BOOST_AUTO_TEST_CASE(OffTheGoldRoadsAWayHasNoLight)
{
    const nobUsual& sawmill = build(BuildingType::Sawmill, 5);
    const nobUsual& quarry = build(BuildingType::Quarry, -5);
    farView::chain::setTab(Tab::Goods);
    farView::goods::toggleGood(GoodType::Boards);
    const GameWorldViewer viewer(VIEWER, world);
    farView::roads::FrameLooks looks(viewer);
    const auto getLight = [&](const nobUsual& building, const Direction dir) {
        const MapPoint flag = building.getFlagPos();
        return looks.getLights({flag, world.getNeighbour(flag, dir)}).front();
    };
    BOOST_TEST(getLight(sawmill, Direction::West) > 0.f);
    // The road of the quarry carries no boards, and east of the sawmill there is none
    BOOST_TEST(getLight(quarry, Direction::East) == 0.f);
    BOOST_TEST(getLight(sawmill, Direction::East) == 0.f);
}

BOOST_AUTO_TEST_CASE(AWayIsPlacedNodeByNodeFromAFlagDrawnOnIt)
{
    const nobUsual& sawmill = build(BuildingType::Sawmill, 5);
    farView::chain::setTab(Tab::Goods);
    farView::goods::toggleGood(GoodType::Boards);
    const std::vector<blueprint::GoldWay> ways = getWays();
    BOOST_TEST_REQUIRE(!ways.empty());
    const std::vector<MapPoint>& nodes = ways.front().nodes;
    farView::goods::Threads threads;
    BOOST_TEST(threads.placeWay(world, nodes).empty());
    // The flag of the sawmill drawn somewhere: the way is placed from it as the nodes lie on the map
    const MapPoint flag = sawmill.getFlagPos();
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

BOOST_AUTO_TEST_SUITE_END()
