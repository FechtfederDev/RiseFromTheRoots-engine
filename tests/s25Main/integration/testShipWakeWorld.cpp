// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "RttrForeachPt.h"
#include "buildings/nobHarborBuilding.h"
#include "factories/BuildingFactory.h"
#include "graphicsMod/ObjectHook.h"
#include "graphicsMod/ShipWake.h"
#include "pathfinding/FindPathForRoad.h"
#include "worldFixtures/SeaWorldWithGCExecution.h"
#include "worldFixtures/initGameRNG.hpp"
#include "world/GameWorldViewer.h"
#include "nodeObjs/noShip.h"
#include "gameTypes/GameTypesOutput.h"
#include "gameData/MapConsts.h"
#include "rttr/test/testHelpers.hpp"
#include <boost/test/unit_test.hpp>
#include <array>

// Wake of the ships (graphics mod, water_wake) in a world: the trails of all ships the player sees, also those out of
// the view, and none of the ships under the fog of war
BOOST_AUTO_TEST_SUITE(ShipWakeWorldSuite)

namespace {
using graphicsMod::shipWake::MAX_POINTS;

/// A ship of player 0 near its harbor, which sails as soon as an exploration expedition is ready
struct SailingShipFixture : public SeaWorldWithGCExecution<2, SeaWorldDefault::width, SeaWorldDefault::height>
{
    const noShip* ship = nullptr;

    SailingShipFixture()
    {
        graphicsMod::shipWake::clear();
        graphicsMod::shipWake::setLevel(1);
        curPlayer = 0;
        GamePlayer& player = world.getPlayer(curPlayer);
        const MapPoint hqFlagPos = world.getNeighbour(player.getHQPos(), Direction::SouthEast);
        const MapPoint hbPos = world.getHarborPoint(HarborId(1));
        auto* harbor = dynamic_cast<nobHarborBuilding*>(
          BuildingFactory::createBuilding(world, BuildingType::HarborBuilding, hbPos, curPlayer, Nation::Romans));
        BOOST_TEST_REQUIRE(harbor);
        world.recalcBQAroundPointBig(hbPos);
        std::vector<Direction> road =
          findPathForRoad(world, hqFlagPos, world.getNeighbour(hbPos, Direction::SouthEast), false);
        BOOST_TEST_REQUIRE(!road.empty());
        BuildRoad(hqFlagPos, false, road);
        MapPoint curPt = hqFlagPos;
        for(const Direction dir : road)
        {
            curPt = world.getNeighbour(curPt, dir);
            SetFlag(curPt);
        }
        MapPoint shipPos(hbPos.x, hbPos.y - 3);
        if(!world.isSeaPoint(shipPos))
            shipPos.y += 6;
        BOOST_TEST_REQUIRE(world.isSeaPoint(shipPos));
        auto& newShip = world.addFigure(shipPos, std::make_unique<noShip>(shipPos, curPlayer));
        player.registerShip(newShip);
        ship = &newShip;
        initGameRNG();
        addStartResources();
        StartStopExplorationExpedition(hbPos, true);
        // (the scouts walk to the harbor, the ship comes and sets out with them)
        RTTR_EXEC_TILL(1000, ship->isOnExplorationExpedition() && ship->isMoving());
    }
    ~SailingShipFixture()
    {
        graphicsMod::shipWake::setLevel(0);
        graphicsMod::shipWake::clear();
    }

    /// A view of a few nodes around pt (as GameWorldView draws it: first and last node)
    static std::array<Position, 2> viewAround(const MapPoint pt)
    {
        return {Position(pt.x - 4, pt.y - 4), Position(pt.x + 4, pt.y + 4)};
    }

    /// The game time of the wake: a second per game frame, so a few nodes of sailing make a whole trail
    double now() const { return em.getCurrentGF() * 1.; }
    /// The map in world pixels (the ground plane with groundY 1)
    PointF period() const
    {
        return PointF(static_cast<float>(world.getWidth() * TR_W), static_cast<float>(world.getHeight() * TR_H));
    }
};
} // namespace

// The ship sails while the view is elsewhere (the same player sees it): when the view comes to it, the wake is there at
// once with the points from the time it was out of the view, not a new one beginning at the ship
BOOST_FIXTURE_TEST_CASE(WakeOfShipOutOfTheView, SailingShipFixture)
{
    const GameWorldViewer viewer(0, world);
    // (the view on the far side of the map)
    const MapPoint farAway((ship->getPos().x + world.getWidth() / 2) % world.getWidth(),
                           (ship->getPos().y + world.getHeight() / 2) % world.getHeight());
    const auto view = viewAround(farAway);
    std::array<float, 4 * MAX_POINTS> pts{};
    const double start = now();
    unsigned sailedGFs = 0;
    for(; sailedGFs < 60 && ship->isMoving(); sailedGFs++)
    {
        BOOST_TEST_REQUIRE(viewer.getVisibility(ship->getPos()) == Visibility::Visible);
        graphicsMod::objectHook::observeShips(viewer, view[0], view[1], now());
        BOOST_TEST(graphicsMod::shipWake::getPoints(pts, period(), 1.f, now()) == 0u);
        em.executeNextEvent(em.getCurrentGF() + 1);
    }
    BOOST_TEST_REQUIRE(sailedGFs >= 8u);
    // Scrolled to the ship
    const auto shipView = viewAround(ship->getPos());
    graphicsMod::objectHook::observeShips(viewer, shipView[0], shipView[1], now());
    const unsigned n = graphicsMod::shipWake::getPoints(pts, period(), 1.f, now());
    BOOST_TEST_REQUIRE(n >= 4u);
    // The oldest point is from the time out of the view (the trail was not started anew)
    BOOST_TEST(pts[4 * (n - 1) + 3] >= 2. * graphicsMod::shipWake::TRAIL_STEP_S);
    BOOST_TEST(pts[4 * (n - 1) + 3] <= now() - start);
}

// A ship under the fog of war of the viewer leaves no wake, in the view or not: nothing tells where it sails
BOOST_FIXTURE_TEST_CASE(NoWakeUnderFog, SailingShipFixture)
{
    // (player 1 has seen the sea of player 0 once, it lies under the fog of war now)
    RTTR_FOREACH_PT(MapPoint, world.getSize())
    {
        world.setVisibility(pt, 1, Visibility::FogOfWar);
    }
    const GameWorldViewer viewer(1, world);
    std::array<float, 4 * MAX_POINTS> pts{};
    for(unsigned i = 0; i < 30 && ship->isMoving(); i++)
    {
        BOOST_TEST_REQUIRE(viewer.getVisibility(ship->getPos()) == Visibility::FogOfWar);
        const auto view = viewAround(ship->getPos());
        graphicsMod::objectHook::observeShips(viewer, view[0], view[1], now());
        BOOST_TEST(graphicsMod::shipWake::getPoints(pts, period(), 1.f, now()) == 0u);
        em.executeNextEvent(em.getCurrentGF() + 1);
    }
    // The owner sees it and its wake
    const GameWorldViewer owner(0, world);
    for(unsigned i = 0; i < 5 && ship->isMoving(); i++)
    {
        const auto view = viewAround(ship->getPos());
        graphicsMod::objectHook::observeShips(owner, view[0], view[1], now());
        em.executeNextEvent(em.getCurrentGF() + 1);
    }
    BOOST_TEST(graphicsMod::shipWake::getPoints(pts, period(), 1.f, now()) >= 2u);
}

BOOST_AUTO_TEST_SUITE_END()
