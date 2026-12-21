// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "buildings/nobUsual.h"
#include "factories/BuildingFactory.h"
#include "graphicsMod/farview/FarViewWorkshopCauses.h"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include <boost/test/unit_test.hpp>
#include <vector>

namespace causes = graphicsMod::farView::workshopCauses;
using causes::Cause;
using causes::Symbol;

namespace {
/// Two players, the workshops five nodes east of the headquarters of the first
using CausesFixture = WorldFixture<CreateEmptyWorld, 2, 40, 40>;

constexpr unsigned VIEWER = 0;
constexpr unsigned BELOW = 50;
/// Game frames for a worker to walk from the headquarters and look round once
constexpr unsigned WALK_GF = (7 * 20) + 60;
constexpr unsigned LOOK_GF = 400;

nobUsual& buildConnected(CausesFixture& fixture, const BuildingType type)
{
    fixture.addStartResources();
    GameWorld& world = fixture.world;
    const MapPoint pt = world.getPlayer(VIEWER).getHQPos() + MapPoint(5, 0);
    auto* building = dynamic_cast<nobUsual*>(BuildingFactory::createBuilding(world, type, pt, VIEWER, Nation::Romans));
    BOOST_TEST_REQUIRE(building);
    world.BuildRoad(VIEWER, false, world.getNeighbour(pt, Direction::SouthEast),
                    std::vector<Direction>(5, Direction::West));
    return *building;
}
} // namespace

BOOST_AUTO_TEST_SUITE(FarViewWorkshopCausesWorldSuite)

BOOST_FIXTURE_TEST_CASE(AWorkshopNoWorkerCanReachShowsNoWorker, CausesFixture)
{
    // Without a road no worker comes
    const MapPoint pt = world.getPlayer(VIEWER).getHQPos() + MapPoint(5, 0);
    auto* sawmill = dynamic_cast<nobUsual*>(
      BuildingFactory::createBuilding(world, BuildingType::Sawmill, pt, VIEWER, Nation::Romans));
    BOOST_TEST_REQUIRE(sawmill);
    RTTR_SKIP_GFS(WALK_GF);
    const causes::Facts facts = causes::getFacts(world, *sawmill);
    BOOST_TEST(!facts.hasWorker);
    BOOST_TEST((causes::getSymbols(facts, BELOW) == std::vector<Symbol>{{Cause::NoWorker, std::nullopt}}));
}

BOOST_FIXTURE_TEST_CASE(AWoodcutterWithoutTreesShowsNoResources, CausesFixture)
{
    nobUsual& woodcutter = buildConnected(*this, BuildingType::Woodcutter);
    RTTR_EXEC_TILL(WALK_GF, woodcutter.hasWorker());
    RTTR_SKIP_GFS(LOOK_GF);
    const causes::Facts facts = causes::getFacts(world, woodcutter);
    BOOST_TEST_REQUIRE(facts.hasWork.has_value());
    BOOST_TEST(!*facts.hasWork);
    BOOST_TEST((causes::getSymbols(facts, BELOW) == std::vector<Symbol>{{Cause::NoResources, GoodType::Wood}}));
}

BOOST_FIXTURE_TEST_CASE(AFarmWithFreeLandShowsNoCause, CausesFixture)
{
    nobUsual& farm = buildConnected(*this, BuildingType::Farm);
    RTTR_EXEC_TILL(WALK_GF, farm.hasWorker());
    const causes::Facts facts = causes::getFacts(world, farm);
    BOOST_TEST(facts.hasWorker);
    // Waiting to look or walking to his field: the land gives him work, the game knows no cause
    BOOST_TEST(facts.hasWork.value_or(true));
    BOOST_TEST(causes::getSymbols(facts, BELOW).empty());
}

BOOST_FIXTURE_TEST_CASE(TheCausesOfTheWorkshopsOfOthersStayHidden, CausesFixture)
{
    const MapPoint pt = world.getPlayer(1).getHQPos() + MapPoint(5, 0);
    auto* sawmill =
      dynamic_cast<nobUsual*>(BuildingFactory::createBuilding(world, BuildingType::Sawmill, pt, 1, Nation::Romans));
    BOOST_TEST_REQUIRE(sawmill);
    causes::beginFrame();
    causes::add(world, VIEWER, *sawmill, PointF(0.f, 0.f));
    BOOST_TEST(causes::getNumShown() == 0u);
    causes::add(world, 1, *sawmill, PointF(0.f, 0.f));
    BOOST_TEST(causes::getNumShown() == 1u);
    causes::beginFrame();
}

BOOST_AUTO_TEST_SUITE_END()
