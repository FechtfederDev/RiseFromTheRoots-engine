// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "buildings/nobMilitary.h"
#include "factories/BuildingFactory.h"
#include "figures/nofPassiveSoldier.h"
#include "graphicsMod/farview/FarViewGame.h"
#include "graphicsMod/farview/FarViewMapTable.h"
#include "graphicsMod/farview/FarViewMilitaryPlan.h"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include "world/GameWorldViewer.h"
#include "gameTypes/MapTypes.h"
#include "gameData/MilitaryConsts.h"
#include <boost/test/unit_test.hpp>
#include <memory>
#include <optional>

namespace farView = graphicsMod::farView;
namespace mapTable = graphicsMod::farView::mapTable;
namespace militaryPlan = graphicsMod::farView::militaryPlan;

namespace {
/// Two players far enough apart that the viewer does not see the land of the other
using EnemyFixture = WorldFixture<CreateEmptyWorld, 2, 40, 40>;

constexpr unsigned VIEWER = 0;
constexpr unsigned ENEMY = 1;

/// The map table shown with the marks of enemies
mapTable::Params getShownParams()
{
    mapTable::Params params{true, 1.f, 5.f, 2.5f};
    params.enemies = 0.8f;
    return params;
}

/// A building of the type for the player beside the headquarters of it
noBaseBuilding& build(GameWorld& world, const BuildingType type, const unsigned player)
{
    const MapPoint pt = world.makeMapPoint(world.getPlayer(player).getHQPos() + Position(4, 0));
    noBaseBuilding* building = BuildingFactory::createBuilding(world, type, pt, player, Nation::Romans);
    BOOST_TEST_REQUIRE(building);
    return *building;
}

/// Soldiers of the rank into the military building, as if they walked in
void addSoldiers(GameWorld& world, nobMilitary& building, const unsigned count, const unsigned rank)
{
    const MapPoint pt = building.getPos();
    for(unsigned i = 0; i < count; i++)
    {
        auto& soldier = world.addFigure(
          pt, std::make_unique<nofPassiveSoldier>(pt, building.getPlayer(), &building, &building, rank));
        world.getPlayer(building.getPlayer()).increaseInventoryJob(soldier.getJobType(), 1);
        soldier.walkToGoal();
    }
    BOOST_TEST_REQUIRE(building.getNumTroops() == count);
}

std::optional<farView::Spot> markOf(const GameWorld& world, const noBaseBuilding& building, const Visibility visibility)
{
    return farView::getEnemyMark(world, getShownParams(), VIEWER, visibility, building, PointF(100.f, 200.f));
}
} // namespace

BOOST_AUTO_TEST_SUITE(FarViewMapTableSuite)

BOOST_FIXTURE_TEST_CASE(AnEnemyBuildingInTheFogOfWarBearsNoMark, EnemyFixture)
{
    const noBaseBuilding& tower = build(world, BuildingType::Watchtower, ENEMY);
    const GameWorldViewer viewer(VIEWER, world);
    // The viewer never saw the land of the enemy: no mark
    BOOST_TEST_REQUIRE((viewer.getVisibility(tower.getPos()) != Visibility::Visible));
    BOOST_TEST(!markOf(world, tower, viewer.getVisibility(tower.getPos())));
    // Seen once, now in the fog of war: the map shows what was seen, the mark nothing
    BOOST_TEST(!markOf(world, tower, Visibility::FogOfWar));
    BOOST_TEST(!markOf(world, tower, Visibility::Invisible));
    // Seen now: the mark in the colour of the enemy
    world.makeVisibleAroundPoint(tower.getPos(), 1, VIEWER);
    BOOST_TEST_REQUIRE((viewer.getVisibility(tower.getPos()) == Visibility::Visible));
    const std::optional<farView::Spot> mark = markOf(world, tower, viewer.getVisibility(tower.getPos()));
    BOOST_TEST_REQUIRE(mark.has_value());
    BOOST_TEST((mark->kind == farView::SpotKind::EnemyMark));
    BOOST_TEST(mark->color == world.getPlayer(ENEMY).color);
}

BOOST_FIXTURE_TEST_CASE(TheMarkOfAnEnemyIsTheSameWhateverItsTroops, EnemyFixture)
{
    auto& empty = static_cast<nobMilitary&>(build(world, BuildingType::Watchtower, ENEMY));
    const std::optional<farView::Spot> withoutTroops = markOf(world, empty, Visibility::Visible);
    addSoldiers(world, empty, 1, 0);
    const std::optional<farView::Spot> withAPrivate = markOf(world, empty, Visibility::Visible);
    const noBaseBuilding& fortress = build(world, BuildingType::Fortress, VIEWER);
    BOOST_TEST_REQUIRE(withoutTroops.has_value());
    BOOST_TEST_REQUIRE(withAPrivate.has_value());
    BOOST_TEST(withoutTroops->radius == withAPrivate->radius);
    BOOST_TEST(withoutTroops->strength == withAPrivate->strength);
    BOOST_TEST(withoutTroops->x == withAPrivate->x);
    BOOST_TEST(withoutTroops->y == withAPrivate->y);
    // The own fortress bears no mark of an enemy
    BOOST_TEST(!markOf(world, fortress, Visibility::Visible));
}

BOOST_FIXTURE_TEST_CASE(ACatapultOfAnEnemyHasNoBand, EnemyFixture)
{
    const noBaseBuilding& catapult = build(world, BuildingType::Catapult, ENEMY);
    const std::optional<farView::Spot> mark = markOf(world, catapult, Visibility::Visible);
    BOOST_TEST_REQUIRE(mark.has_value());
    // The same plain mark as over a military building, no reach
    BOOST_TEST((mark->kind == farView::SpotKind::EnemyMark));
    // The plan lights only what the viewer owns: the band of the catapult never comes of it
    BOOST_TEST(!militaryPlan::isHighlighted(VIEWER, ENEMY, BuildingType::Catapult, {}, militaryPlan::Choice{}));
}

BOOST_FIXTURE_TEST_CASE(NoMarkWithoutTheMapTableOrItsMarks, EnemyFixture)
{
    const noBaseBuilding& tower = build(world, BuildingType::Watchtower, ENEMY);
    mapTable::Params params = getShownParams();
    params.enemies = 0.f;
    BOOST_TEST(!farView::getEnemyMark(world, params, VIEWER, Visibility::Visible, tower, PointF(0.f, 0.f)));
    params = getShownParams();
    params.isShown = false;
    BOOST_TEST(!farView::getEnemyMark(world, params, VIEWER, Visibility::Visible, tower, PointF(0.f, 0.f)));
}

BOOST_AUTO_TEST_SUITE_END()
