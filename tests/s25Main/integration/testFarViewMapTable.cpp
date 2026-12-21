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

/// The map table shown with the highlight of enemies
mapTable::Params getShownParams()
{
    mapTable::Params params{true, 1.f, 5.f, 2.5f};
    params.enemies = 0.8f;
    return params;
}

/// A building of the type for the player beside the headquarters of it (by offset)
noBaseBuilding& build(GameWorld& world, const BuildingType type, const unsigned player,
                      const Position& offset = Position(4, 0))
{
    const MapPoint pt = world.makeMapPoint(world.getPlayer(player).getHQPos() + offset);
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

float highlightOf(const GameWorld& world, const noBaseBuilding& building, const Visibility visibility)
{
    return farView::getEnemyHighlight(world, getShownParams(), VIEWER, visibility, building);
}

/// The map table shown with the marks of enemies instead of the highlight
mapTable::Params getMarkParams()
{
    mapTable::Params params = getShownParams();
    params.hasEnemyMark = true;
    return params;
}

/// Where the objects draw the foot of a building in the tests
const PointF FOOT(100.f, 200.f);

std::optional<farView::Spot> markOf(const GameWorld& world, const noBaseBuilding& building, const Visibility visibility)
{
    return farView::getEnemyMark(world, getMarkParams(), VIEWER, visibility, building, FOOT);
}
} // namespace

BOOST_AUTO_TEST_SUITE(FarViewMapTableSuite)

BOOST_FIXTURE_TEST_CASE(AnEnemyBuildingInTheFogOfWarIsNotHighlighted, EnemyFixture)
{
    const noBaseBuilding& tower = build(world, BuildingType::Watchtower, ENEMY);
    const GameWorldViewer viewer(VIEWER, world);
    // The viewer never saw the land of the enemy: no highlight
    BOOST_TEST_REQUIRE((viewer.getVisibility(tower.getPos()) != Visibility::Visible));
    BOOST_TEST(highlightOf(world, tower, viewer.getVisibility(tower.getPos())) == 0.f);
    // Seen once, now in the fog of war: the map shows what was seen, the highlight nothing
    BOOST_TEST(highlightOf(world, tower, Visibility::FogOfWar) == 0.f);
    BOOST_TEST(highlightOf(world, tower, Visibility::Invisible) == 0.f);
    // Seen now: highlighted as much as set
    world.makeVisibleAroundPoint(tower.getPos(), 1, VIEWER);
    BOOST_TEST_REQUIRE((viewer.getVisibility(tower.getPos()) == Visibility::Visible));
    BOOST_TEST(highlightOf(world, tower, viewer.getVisibility(tower.getPos())) == getShownParams().enemies);
}

BOOST_FIXTURE_TEST_CASE(TheHighlightOfAnEnemyIsTheSameWhateverItsTroops, EnemyFixture)
{
    auto& tower = static_cast<nobMilitary&>(build(world, BuildingType::Watchtower, ENEMY));
    const float withoutTroops = highlightOf(world, tower, Visibility::Visible);
    addSoldiers(world, tower, 1, 0);
    const float withAPrivate = highlightOf(world, tower, Visibility::Visible);
    BOOST_TEST(withoutTroops > 0.f);
    BOOST_TEST(withoutTroops == withAPrivate);
    // The own fortress is not highlighted as an enemy
    const noBaseBuilding& fortress = build(world, BuildingType::Fortress, VIEWER);
    BOOST_TEST(highlightOf(world, fortress, Visibility::Visible) == 0.f);
}

BOOST_FIXTURE_TEST_CASE(ACatapultOfAnEnemyIsHighlightedWithoutItsReach, EnemyFixture)
{
    const noBaseBuilding& catapult = build(world, BuildingType::Catapult, ENEMY);
    // Highlighted as a military building of an enemy
    BOOST_TEST(highlightOf(world, catapult, Visibility::Visible) == getShownParams().enemies);
    // The plan lights only what the viewer owns: the band of the catapult never comes of it
    BOOST_TEST(!militaryPlan::isHighlighted(VIEWER, ENEMY, BuildingType::Catapult, {}, militaryPlan::Choice{}));
}

BOOST_FIXTURE_TEST_CASE(NoHighlightOfEnemiesWithoutTheMapTableOrItsSetting, EnemyFixture)
{
    const noBaseBuilding& tower = build(world, BuildingType::Watchtower, ENEMY);
    mapTable::Params params = getShownParams();
    params.enemies = 0.f;
    BOOST_TEST(farView::getEnemyHighlight(world, params, VIEWER, Visibility::Visible, tower) == 0.f);
    params = getShownParams();
    params.isShown = false;
    BOOST_TEST(farView::getEnemyHighlight(world, params, VIEWER, Visibility::Visible, tower) == 0.f);
    // A workshop of an enemy is no military building
    const noBaseBuilding& woodcutter = build(world, BuildingType::Woodcutter, ENEMY, Position(4, 4));
    BOOST_TEST(highlightOf(world, woodcutter, Visibility::Visible) == 0.f);
}

BOOST_FIXTURE_TEST_CASE(WithTheMarkAnEnemyIsMarkedOnlyWhereSeenNowAndStillHighlighted, EnemyFixture)
{
    const noBaseBuilding& tower = build(world, BuildingType::Watchtower, ENEMY);
    BOOST_TEST(!markOf(world, tower, Visibility::FogOfWar));
    BOOST_TEST(!markOf(world, tower, Visibility::Invisible));
    const std::optional<farView::Spot> mark = markOf(world, tower, Visibility::Visible);
    BOOST_TEST_REQUIRE(mark.has_value());
    BOOST_TEST((mark->kind == farView::SpotKind::EnemyMark));
    BOOST_TEST(mark->color == world.getPlayer(ENEMY).color);
    // The mark besides the highlight, both only where seen now
    BOOST_TEST(farView::getEnemyHighlight(world, getMarkParams(), VIEWER, Visibility::Visible, tower) > 0.f);
    BOOST_TEST(farView::getEnemyHighlight(world, getMarkParams(), VIEWER, Visibility::FogOfWar, tower) == 0.f);
    // Without the switch no mark
    BOOST_TEST(!farView::getEnemyMark(world, getShownParams(), VIEWER, Visibility::Visible, tower, FOOT));
}

BOOST_FIXTURE_TEST_CASE(TheMarkOfAnEnemyIsTheSameWhateverItsTroopsAndLiesAsTheOwnCircle, EnemyFixture)
{
    auto& tower = static_cast<nobMilitary&>(build(world, BuildingType::Watchtower, ENEMY));
    const std::optional<farView::Spot> withoutTroops = markOf(world, tower, Visibility::Visible);
    addSoldiers(world, tower, 1, 0);
    const std::optional<farView::Spot> withAPrivate = markOf(world, tower, Visibility::Visible);
    BOOST_TEST_REQUIRE(withoutTroops.has_value());
    BOOST_TEST_REQUIRE(withAPrivate.has_value());
    BOOST_TEST(withoutTroops->radius == withAPrivate->radius);
    BOOST_TEST(withoutTroops->strength == withAPrivate->strength);
    // In the middle of the ground of the building, as the circle under an own one of its size
    const PointF middle = FOOT + militaryPlan::getGroundMiddle(tower.getSize(), tower.getNation());
    BOOST_TEST(withAPrivate->x == middle.x);
    BOOST_TEST(withAPrivate->y == middle.y);
    const noBaseBuilding& fortress = build(world, BuildingType::Fortress, ENEMY, Position(-4, 4));
    const std::optional<farView::Spot> onFortress = markOf(world, fortress, Visibility::Visible);
    BOOST_TEST_REQUIRE(onFortress.has_value());
    BOOST_TEST(onFortress->y
               == (FOOT + militaryPlan::getGroundMiddle(BuildingQuality::Castle, fortress.getNation())).y);
    BOOST_TEST(onFortress->radius == withAPrivate->radius);
    // The own fortress and a catapult of an enemy: no mark, the mark without a band
    BOOST_TEST(!markOf(world, build(world, BuildingType::Fortress, VIEWER), Visibility::Visible));
    const std::optional<farView::Spot> onCatapult =
      markOf(world, build(world, BuildingType::Catapult, ENEMY, Position(4, 4)), Visibility::Visible);
    BOOST_TEST_REQUIRE(onCatapult.has_value());
    BOOST_TEST((onCatapult->kind == farView::SpotKind::EnemyMark));
}

BOOST_AUTO_TEST_SUITE_END()
