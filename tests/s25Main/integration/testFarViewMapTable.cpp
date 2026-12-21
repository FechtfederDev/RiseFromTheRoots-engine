// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "buildings/nobHQ.h"
#include "buildings/nobMilitary.h"
#include "factories/BuildingFactory.h"
#include "figures/nofPassiveSoldier.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/SpriteHook.h"
#include "graphicsMod/farview/FarViewGame.h"
#include "graphicsMod/farview/FarViewMapTable.h"
#include "graphicsMod/farview/FarViewMilitaryPlan.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewOverlay.h"
#include "graphicsMod/farview/FarViewThreads.h"
#include "graphicsMod/frame/FrameContext.h"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include "world/GameWorldViewer.h"
#include "gameTypes/MapTypes.h"
#include "gameData/MilitaryConsts.h"
#include <boost/test/unit_test.hpp>
#include <array>
#include <cmath>
#include <memory>
#include <optional>
#include <vector>

namespace farView = graphicsMod::farView;
namespace mapTable = graphicsMod::farView::mapTable;
namespace militaryPlan = graphicsMod::farView::militaryPlan;
namespace overlay = graphicsMod::farView::overlay;
namespace reg = graphicsMod::reg;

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

/// The military view as a plan without the map table
const militaryPlan::Params PLAN{1.f, 0.2f, 1.f};

/// The plan with the map table shown and the light of enemy soldiers
farView::SoldierLighting getEnemyLighting()
{
    mapTable::Params table = getShownParams();
    table.enemySoldiers = 0.8f;
    return farView::SoldierLighting{PLAN, table};
}
/// Where a fight is drawn in the tests (its node) and the quads of the bodies of its fighters left and right of it
const DrawPoint FIGHT(100, 200);
constexpr std::array<GLfloat, 8> LEFT_QUAD{80.f, 180.f, 80.f, 200.f, 96.f, 200.f, 96.f, 180.f};
constexpr std::array<GLfloat, 8> RIGHT_QUAD{104.f, 180.f, 104.f, 200.f, 120.f, 200.f, 120.f, 180.f};

/// The military view as a plan on its map table, nothing chosen in its window, the players in colours of their own
struct MapTableFixture : EnemyFixture
{
    MapTableFixture()
    {
        world.getPlayer(VIEWER).color = 0xFF0079DBu;
        world.getPlayer(ENEMY).color = 0xFF9A75BEu;
        reg::resetToDefaults();
        for(const reg::Key key :
            {reg::Key::ui_theme, reg::Key::far_view, reg::Key::far_view_sites, reg::Key::far_view_military_plan,
             reg::Key::far_view_military_table, reg::Key::far_view_military_enemy_mark})
            reg::set(key, 1);
        reg::set(reg::Key::far_view_mode, static_cast<int>(farView::View::Military));
        militaryPlan::clearChoice();
        BOOST_TEST_REQUIRE(mapTable::hasRuneCircle(mapTable::getParams()));
    }
    ~MapTableFixture()
    {
        militaryPlan::clearChoice();
        reg::resetToDefaults();
    }

    const noBaseBuilding& getHeadquarters(const unsigned player) const
    {
        const auto* headquarters = world.getSpecObj<noBaseBuilding>(world.getPlayer(player).getHQPos());
        BOOST_TEST_REQUIRE(headquarters);
        return *headquarters;
    }

    /// The spots a frame of the viewer draws for the building
    std::vector<farView::Spot> getSpots(const noBaseBuilding& building) const
    {
        const GameWorldViewer viewer(VIEWER, world);
        graphicsMod::frame::FrameContext context;
        context.world.viewer = &viewer;
        farView::goods::Threads threads;
        overlay::begin();
        farView::observeObject(context, threads, world, building, DrawPoint(100, 200));
        std::vector<farView::Spot> spots = overlay::getSpots();
        overlay::begin();
        return spots;
    }
};

/// The players of a fight in colours of their own, as the game gives every player one
struct FightFixture : EnemyFixture
{
    FightFixture()
    {
        world.getPlayer(VIEWER).color = 0xFF0079DBu;
        world.getPlayer(ENEMY).color = 0xFF9A75BEu;
    }
};

graphicsMod::spriteHook::Arrays arraysOf(const std::array<GLfloat, 8>& quad)
{
    graphicsMod::spriteHook::Arrays arrays;
    arrays.vertices = quad.data();
    arrays.texCoords = quad.data();
    return arrays;
}

const PointF FIGHT_FOOT(static_cast<float>(FIGHT.x), static_cast<float>(FIGHT.y));

std::optional<farView::SoldierLight> lightOf(const GameWorld& world, const farView::SoldierLighting& lighting,
                                             const unsigned owner, const Visibility visibility)
{
    return farView::getSoldierLight(world, lighting, VIEWER, owner, visibility, FIGHT_FOOT);
}

/// The fighters of a fight of the viewer against the enemy (the viewer drawn first), seen now, as the plan lights them
std::vector<farView::FightLight::Fighter> getFighters(const GameWorld& world,
                                                      const farView::SoldierLighting& lighting = {PLAN, {}})
{
    return {{world.getPlayer(VIEWER).color, lightOf(world, lighting, VIEWER, Visibility::Visible)},
            {world.getPlayer(ENEMY).color, lightOf(world, lighting, ENEMY, Visibility::Visible)}};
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

BOOST_FIXTURE_TEST_CASE(TheOwnHeadquartersBearsItsCircleOnTheMapTableOnly, MapTableFixture)
{
    const noBaseBuilding& headquarters = getHeadquarters(VIEWER);
    BOOST_TEST(farView::isHighlightedBuilding(VIEWER, headquarters));
    const std::vector<farView::Spot> spots = getSpots(headquarters);
    BOOST_TEST_REQUIRE(spots.size() == 1u);
    BOOST_TEST(spots[0].strength == militaryPlan::HEADQUARTERS_POWER);
    BOOST_TEST(spots[0].color == world.getPlayer(VIEWER).color);
    BOOST_TEST(spots[0].risesInColor);
    // A type chosen in the window: not the headquarters
    militaryPlan::chooseType(BuildingType::Fortress);
    BOOST_TEST(!farView::isHighlightedBuilding(VIEWER, headquarters));
    BOOST_TEST(getSpots(headquarters).empty());
    militaryPlan::clearChoice();
    // Without the map table as any other store
    reg::set(reg::Key::far_view_military_table, 0);
    BOOST_TEST(!farView::isHighlightedBuilding(VIEWER, headquarters));
    BOOST_TEST(getSpots(headquarters).empty());
}

BOOST_FIXTURE_TEST_CASE(TheHeadquartersOfAnEnemyBearsItsCircleInPlaceOfTheMarkOnlyWhereSeenNow, MapTableFixture)
{
    const noBaseBuilding& headquarters = getHeadquarters(ENEMY);
    // Never seen: nothing
    BOOST_TEST(getSpots(headquarters).empty());
    BOOST_TEST(!markOf(world, headquarters, Visibility::FogOfWar));
    BOOST_TEST(highlightOf(world, headquarters, Visibility::FogOfWar) == 0.f);
    world.makeVisibleAroundPoint(headquarters.getPos(), 1, VIEWER);
    const std::vector<farView::Spot> spots = getSpots(headquarters);
    // One circle, as strong as the own, no mark besides
    BOOST_TEST_REQUIRE(spots.size() == 1u);
    const std::vector<farView::Spot> own = getSpots(getHeadquarters(VIEWER));
    BOOST_TEST_REQUIRE(own.size() == 1u);
    BOOST_TEST((spots[0].kind != farView::SpotKind::EnemyMark));
    BOOST_TEST(spots[0].strength == own[0].strength);
    BOOST_TEST(spots[0].risesInColor);
    BOOST_TEST(spots[0].color == world.getPlayer(ENEMY).color);
    BOOST_TEST(highlightOf(world, headquarters, Visibility::Visible) == getShownParams().enemies);
    // Other soldiers in it: the same circle
    PeopleCounts generals;
    generals[Job::General] = 20;
    world.getPlayer(ENEMY).getHQ()->addToInventory(generals, true);
    const std::vector<farView::Spot> withGenerals = getSpots(headquarters);
    BOOST_TEST_REQUIRE(withGenerals.size() == 1u);
    BOOST_TEST(std::floor(withGenerals[0].radius) == std::floor(spots[0].radius));
    BOOST_TEST(withGenerals[0].strength == spots[0].strength);
    // Without the circles the plain mark of every enemy
    mapTable::Params params = getMarkParams();
    params.rune = 0.f;
    const auto mark = farView::getEnemyMark(world, params, VIEWER, Visibility::Visible, headquarters, FOOT);
    BOOST_TEST_REQUIRE(mark.has_value());
    BOOST_TEST((mark->kind == farView::SpotKind::EnemyMark));
    // An ally is no enemy
    for(const unsigned player : {VIEWER, ENEMY})
        world.getPlayer(player).team = Team::Team1;
    for(const unsigned player : {VIEWER, ENEMY})
        world.getPlayer(player).makeStartPacts();
    BOOST_TEST_REQUIRE(world.getPlayer(VIEWER).isAlly(ENEMY));
    BOOST_TEST(getSpots(headquarters).empty());
}

BOOST_FIXTURE_TEST_CASE(AnOwnSoldierFightingKeepsHisLightAtHisSideOfTheFight, FightFixture)
{
    const auto ownColor = world.getPlayer(VIEWER).color;
    const auto enemyColor = world.getPlayer(ENEMY).color;
    const PointF foot = FIGHT_FOOT;
    const std::optional<farView::SoldierLight> walking = lightOf(world, {PLAN, {}}, VIEWER, Visibility::Visible);
    BOOST_TEST_REQUIRE(walking.has_value());
    farView::FightLight fight(FIGHT, getFighters(world));
    const auto left = arraysOf(LEFT_QUAD);
    const auto right = arraysOf(RIGHT_QUAD);
    // The own fighter keeps his colours as walking, his armour (no player colour) with him, the enemy not
    fight.onSprite(ownColor, &left, 4);
    BOOST_TEST(fight.getHighlight() == walking->highlight);
    fight.onSprite(0, nullptr, 4);
    BOOST_TEST(fight.getHighlight() == walking->highlight);
    fight.onSprite(enemyColor, &right, 8);
    BOOST_TEST(fight.getHighlight() == 0.f);
    // His light as walking, at his side of the fight
    const std::vector<farView::Spot> spots = fight.getSpots();
    BOOST_TEST_REQUIRE(spots.size() == 1u);
    BOOST_TEST(spots[0].x < foot.x);
    BOOST_TEST(spots[0].y == walking->spot.y);
    BOOST_TEST(spots[0].radius == walking->spot.radius);
    BOOST_TEST(spots[0].strength == walking->spot.strength);
    BOOST_TEST(spots[0].color == walking->spot.color);
    // Drawn second he stands right: the fight draws its left fighter first, whatever his sprite of the frame
    farView::FightLight second(FIGHT, getFighters(world));
    second.onSprite(enemyColor, &right, 8);
    second.onSprite(ownColor, &left, 8);
    BOOST_TEST_REQUIRE(second.getSpots().size() == 1u);
    BOOST_TEST(second.getSpots()[0].x > foot.x);
    BOOST_TEST(second.getSpots()[0].x - foot.x == foot.x - spots[0].x);
}

BOOST_FIXTURE_TEST_CASE(AnOwnSoldierDyingInAFightKeepsHisLightAtTheSideOfHisSprite, FightFixture)
{
    // The winner left the fight: only the dying one is drawn
    farView::FightLight fight(FIGHT, getFighters(world));
    const auto right = arraysOf(RIGHT_QUAD);
    fight.onSprite(world.getPlayer(VIEWER).color, &right, 8);
    BOOST_TEST(fight.getHighlight() > 0.f);
    BOOST_TEST_REQUIRE(fight.getSpots().size() == 1u);
    BOOST_TEST(fight.getSpots()[0].x > static_cast<float>(FIGHT.x));
    // A dying enemy: no light
    farView::FightLight enemy(FIGHT, getFighters(world));
    enemy.onSprite(world.getPlayer(ENEMY).color, &right, 8);
    BOOST_TEST(enemy.getHighlight() == 0.f);
    BOOST_TEST(enemy.getSpots().empty());
}

BOOST_FIXTURE_TEST_CASE(AnEnemySoldierGlowsInTheColourOfHisOwnerOnlyWhereSeenNow, EnemyFixture)
{
    const farView::SoldierLighting lighting = getEnemyLighting();
    const std::optional<farView::SoldierLight> seen = lightOf(world, lighting, ENEMY, Visibility::Visible);
    BOOST_TEST_REQUIRE(seen.has_value());
    BOOST_TEST(seen->highlight == lighting.table.enemySoldiers);
    BOOST_TEST(seen->spot.color == world.getPlayer(ENEMY).color);
    BOOST_TEST(seen->spot.strength > 0.f);
    // As large as the light of an own soldier, at the same place
    const std::optional<farView::SoldierLight> own = lightOf(world, lighting, VIEWER, Visibility::Visible);
    BOOST_TEST_REQUIRE(own.has_value());
    BOOST_TEST(seen->spot.radius == own->spot.radius);
    BOOST_TEST(seen->spot.x == own->spot.x);
    BOOST_TEST(seen->spot.y == own->spot.y);
    // In the fog of war and never seen: nothing, the own soldier lit wherever he is
    BOOST_TEST(!lightOf(world, lighting, ENEMY, Visibility::FogOfWar));
    BOOST_TEST(!lightOf(world, lighting, ENEMY, Visibility::Invisible));
    BOOST_TEST(lightOf(world, lighting, VIEWER, Visibility::FogOfWar).has_value());
}

BOOST_FIXTURE_TEST_CASE(NoLightOfEnemySoldiersWithoutTheMapTableItsSettingOrOfAnAlly, EnemyFixture)
{
    farView::SoldierLighting lighting = getEnemyLighting();
    lighting.table.enemySoldiers = 0.f;
    BOOST_TEST(!lightOf(world, lighting, ENEMY, Visibility::Visible));
    lighting = getEnemyLighting();
    lighting.table.isShown = false;
    BOOST_TEST(!lightOf(world, lighting, ENEMY, Visibility::Visible));
    // The own soldier keeps the light of the plan without the map table
    BOOST_TEST(lightOf(world, lighting, VIEWER, Visibility::Visible).has_value());
    // An ally is no enemy
    world.getPlayer(VIEWER).team = Team::Team1;
    world.getPlayer(ENEMY).team = Team::Team1;
    for(unsigned i = 0; i < world.getNumPlayers(); i++)
        world.getPlayer(i).makeStartPacts();
    BOOST_TEST_REQUIRE(world.getPlayer(VIEWER).isAlly(ENEMY));
    BOOST_TEST(!lightOf(world, getEnemyLighting(), ENEMY, Visibility::Visible));
}

BOOST_FIXTURE_TEST_CASE(InAFightTheEnemySeenGlowsInHisColourAtHisSide, FightFixture)
{
    const farView::SoldierLighting lighting = getEnemyLighting();
    farView::FightLight fight(FIGHT, getFighters(world, lighting));
    const auto left = arraysOf(LEFT_QUAD);
    const auto right = arraysOf(RIGHT_QUAD);
    fight.onSprite(world.getPlayer(VIEWER).color, &left, 8);
    BOOST_TEST(fight.getHighlight() == 1.f);
    fight.onSprite(world.getPlayer(ENEMY).color, &right, 8);
    BOOST_TEST(fight.getHighlight() == lighting.table.enemySoldiers);
    // A sprite of a colour of no fighter is not highlighted
    fight.onSprite(0xFF123456u, &right, 4);
    BOOST_TEST(fight.getHighlight() == 0.f);
    const std::vector<farView::Spot> spots = fight.getSpots();
    BOOST_TEST_REQUIRE(spots.size() == 2u);
    BOOST_TEST(spots[0].x < FIGHT_FOOT.x);
    BOOST_TEST(spots[0].color != world.getPlayer(ENEMY).color);
    BOOST_TEST(spots[1].x > FIGHT_FOOT.x);
    BOOST_TEST(spots[1].color == world.getPlayer(ENEMY).color);
}

BOOST_AUTO_TEST_SUITE_END()
