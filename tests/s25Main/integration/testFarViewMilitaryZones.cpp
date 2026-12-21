// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "RttrForeachPt.h"
#include "buildings/nobMilitary.h"
#include "factories/BuildingFactory.h"
#include "figures/nofPassiveSoldier.h"
#include "graphicsMod/farview/FarViewMilitaryZones.h"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include "world/GameWorldViewer.h"
#include "gameTypes/MapTypes.h"
#include <boost/test/unit_test.hpp>
#include <memory>
#include <vector>

namespace militaryZones = graphicsMod::farView::militaryZones;
using militaryZones::Zone;

namespace {
/// Two players far enough apart that the viewer does not see the land of the other
using ZonesFixture = WorldFixture<CreateEmptyWorld, 2, 40, 40>;
/// The viewer alone: his military buildings are far from any enemy until told otherwise
using AloneFixture = WorldFixture<CreateEmptyWorld, 1, 40, 40>;

constexpr unsigned VIEWER = 0;
constexpr unsigned ENEMY = 1;
constexpr unsigned BARRACKS_OFFSET = 4;

const uint8_t INLAND = militaryZones::getCode(Zone::Inland);
const uint8_t MIDDLE = militaryZones::getCode(Zone::Middle);
const uint8_t BORDER = militaryZones::getCode(Zone::Border);
const uint8_t ENEMY_LAND = militaryZones::ENEMY_CODE + ENEMY;

MapPoint besideHq(const GameWorld& world, const unsigned player, const int dx)
{
    return world.makeMapPoint(world.getPlayer(player).getHQPos() + Position(dx, 0));
}

/// Barracks of the viewer beside his headquarters, a private in it as if he walked in (none: not yet occupied)
nobMilitary& buildBarracks(GameWorld& world, const bool isOccupied = true)
{
    const MapPoint pt = besideHq(world, VIEWER, BARRACKS_OFFSET);
    auto* building = dynamic_cast<nobMilitary*>(
      BuildingFactory::createBuilding(world, BuildingType::Barracks, pt, VIEWER, Nation::Romans));
    BOOST_TEST_REQUIRE(building);
    if(isOccupied)
    {
        auto& soldier = world.addFigure(pt, std::make_unique<nofPassiveSoldier>(pt, VIEWER, building, building, 0));
        world.getPlayer(VIEWER).increaseInventoryJob(soldier.getJobType(), 1);
        soldier.walkToGoal();
        BOOST_TEST_REQUIRE(!building->isNewBuilt());
    }
    return *building;
}

std::vector<uint8_t> codesOf(GameWorld& world, const std::vector<MapPoint>& pts)
{
    const GameWorldViewer viewer(VIEWER, world);
    return militaryZones::getCodes(viewer, pts);
}

/// A node of nobody
MapPoint getNobodysNode(const GameWorld& world)
{
    RTTR_FOREACH_PT(MapPoint, world.getSize())
    {
        if(world.getNode(pt).owner == 0u)
            return pt;
    }
    BOOST_TEST_REQUIRE(false);
    return MapPoint::invalid();
}
} // namespace

BOOST_AUTO_TEST_SUITE(FarViewMilitaryZonesSuite)

BOOST_AUTO_TEST_CASE(TheZoneOfAMilitaryBuildingIsWhatItsFlagShows)
{
    BOOST_TEST((militaryZones::getZone(FrontierDistance::Far) == Zone::Inland));
    BOOST_TEST((militaryZones::getZone(FrontierDistance::Mid) == Zone::Middle));
    BOOST_TEST((militaryZones::getZone(FrontierDistance::Harbor) == Zone::Middle));
    BOOST_TEST((militaryZones::getZone(FrontierDistance::Near) == Zone::Border));
    // Every zone has a code of its own, none that of nothing or of an enemy
    BOOST_TEST(INLAND != militaryZones::NO_CODE);
    BOOST_TEST(MIDDLE != INLAND);
    BOOST_TEST(BORDER != MIDDLE);
    BOOST_TEST(BORDER < militaryZones::ENEMY_CODE);
}

BOOST_FIXTURE_TEST_CASE(TheLandOfTheHeadquartersIsInlandAndNobodysLandHasNoZone, AloneFixture)
{
    const std::vector<MapPoint> pts{besideHq(world, VIEWER, 0), besideHq(world, VIEWER, 3), getNobodysNode(world)};
    BOOST_TEST(codesOf(world, pts) == (std::vector<uint8_t>{INLAND, INLAND, militaryZones::NO_CODE}),
               boost::test_tools::per_element());
}

BOOST_FIXTURE_TEST_CASE(TheOwnLandLiesInTheZoneOfTheNearestBuildingHoldingIt, AloneFixture)
{
    nobMilitary& barracks = buildBarracks(world);
    BOOST_TEST_REQUIRE((barracks.getFrontierDistance() == FrontierDistance::Far));
    const std::vector<MapPoint> pts{besideHq(world, VIEWER, -2), besideHq(world, VIEWER, BARRACKS_OFFSET + 3),
                                    besideHq(world, VIEWER, BARRACKS_OFFSET + 7)};
    BOOST_TEST_REQUIRE(world.getNode(pts.back()).owner == VIEWER + 1u);
    // Far from the enemy all of it is inland
    BOOST_TEST(codesOf(world, pts) == (std::vector<uint8_t>{INLAND, INLAND, INLAND}), boost::test_tools::per_element());
    // An enemy comes within reach: the land nearer to the barracks than to the headquarters is in the middle
    barracks.newEnemyMilitaryBuilding(FrontierDistance::Mid);
    BOOST_TEST(codesOf(world, pts) == (std::vector<uint8_t>{INLAND, MIDDLE, MIDDLE}), boost::test_tools::per_element());
    // Next to him it is the border
    barracks.newEnemyMilitaryBuilding(FrontierDistance::Near);
    BOOST_TEST(codesOf(world, pts) == (std::vector<uint8_t>{INLAND, BORDER, BORDER}), boost::test_tools::per_element());
}

BOOST_FIXTURE_TEST_CASE(OfTwoBuildingsAsNearTheHigherZoneWins, AloneFixture)
{
    nobMilitary& barracks = buildBarracks(world);
    barracks.newEnemyMilitaryBuilding(FrontierDistance::Near);
    // Half way between the headquarters and the barracks
    const MapPoint between = besideHq(world, VIEWER, BARRACKS_OFFSET / 2);
    BOOST_TEST(codesOf(world, {between}) == (std::vector<uint8_t>{BORDER}), boost::test_tools::per_element());
}

BOOST_FIXTURE_TEST_CASE(AMilitaryBuildingNotYetOccupiedHoldsNoZone, AloneFixture)
{
    nobMilitary& barracks = buildBarracks(world, false);
    barracks.newEnemyMilitaryBuilding(FrontierDistance::Near);
    BOOST_TEST(codesOf(world, {barracks.getPos()}) == (std::vector<uint8_t>{INLAND}), boost::test_tools::per_element());
}

BOOST_FIXTURE_TEST_CASE(TheLandOfAnEnemyIsMarkedOnlyWhereSeenOrRemembered, ZonesFixture)
{
    const MapPoint seen = besideHq(world, ENEMY, 0);
    const MapPoint remembered = besideHq(world, ENEMY, 2);
    const MapPoint unknown = besideHq(world, ENEMY, -2);
    const std::vector<MapPoint> pts{seen, remembered, unknown};
    BOOST_TEST_REQUIRE(world.getNode(unknown).owner == ENEMY + 1u);
    // The viewer sees nothing of the land of the enemy
    BOOST_TEST(codesOf(world, pts)
                 == (std::vector<uint8_t>{militaryZones::NO_CODE, militaryZones::NO_CODE, militaryZones::NO_CODE}),
               boost::test_tools::per_element());
    world.setVisibility(seen, VIEWER, Visibility::Visible);
    world.setVisibility(remembered, VIEWER, Visibility::Visible);
    world.setVisibility(remembered, VIEWER, Visibility::FogOfWar);
    BOOST_TEST(codesOf(world, pts) == (std::vector<uint8_t>{ENEMY_LAND, ENEMY_LAND, militaryZones::NO_CODE}),
               boost::test_tools::per_element());
    // Under the fog of war the owner stays the one the viewer saw: of the land taken since nothing
    world.setOwner(remembered, 0);
    BOOST_TEST(codesOf(world, {remembered}) == (std::vector<uint8_t>{ENEMY_LAND}), boost::test_tools::per_element());
    world.setOwner(seen, 0);
    BOOST_TEST(codesOf(world, {seen}) == (std::vector<uint8_t>{militaryZones::NO_CODE}),
               boost::test_tools::per_element());
}

BOOST_FIXTURE_TEST_CASE(TheLandOfAnAllyHasNoMark, ZonesFixture)
{
    world.getPlayer(VIEWER).team = Team::Team1;
    world.getPlayer(ENEMY).team = Team::Team1;
    for(unsigned player = 0; player < world.getNumPlayers(); player++)
        world.getPlayer(player).makeStartPacts();
    const MapPoint seen = besideHq(world, ENEMY, 0);
    world.setVisibility(seen, VIEWER, Visibility::Visible);
    BOOST_TEST(codesOf(world, {seen}) == (std::vector<uint8_t>{militaryZones::NO_CODE}),
               boost::test_tools::per_element());
}

BOOST_AUTO_TEST_SUITE_END()
