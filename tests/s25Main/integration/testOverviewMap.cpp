// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "RttrForeachPt.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/overview/OverviewMap.h"
#include "graphicsMod/overview/OverviewScene.h"
#include "graphicsMod/overview/OverviewSnapshot.h"
#include "hd/HdAssets.h"
#include "uiHelper/groundPackage.hpp"
#include "uiHelper/uiHelpers.hpp"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include "world/GameWorldViewer.h"
#include "nodeObjs/noGranite.h"
#include "nodeObjs/noTree.h"
#include "gameData/TerrainDesc.h"
#include "gameData/WorldDescription.h"
#include "rttr/test/LogAccessor.hpp"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace overview = graphicsMod::overview;
namespace reg = graphicsMod::reg;
using overview::Growth;
using overview::Node;
using overview::Sight;
using overview::Snapshot;

namespace {
constexpr unsigned VIEWER = 0;
const Rect MAP_RECT(0, 0, 170, 150);

struct OverviewFixture : uiHelper::Fixture, WorldFixture<CreateEmptyWorld, 2, 64, 64>
{
    ~OverviewFixture()
    {
        reg::set(reg::Key::ui_minimap_picture, reg::entry(reg::Key::ui_minimap_picture).defaultValue);
    }

    unsigned getIndex(const MapPoint pt) const
    {
        return static_cast<unsigned>(pt.y) * world.getSize().x + static_cast<unsigned>(pt.x);
    }
    /// A node the viewer has never seen, as all around it
    MapPoint findUnknown() const
    {
        RTTR_FOREACH_PT(MapPoint, world.getSize())
        {
            const auto isKnown = [this](const MapPoint p, unsigned) {
                return world.calcVisiblityWithAllies(p, VIEWER) != Visibility::Invisible;
            };
            if(!world.checkPointsInRadius(pt, 2, isKnown, true))
                return pt;
        }
        BOOST_FAIL("All of the map is known");
        return MapPoint(0, 0);
    }
};
} // namespace

BOOST_AUTO_TEST_SUITE(OverviewMapSuite)

BOOST_FIXTURE_TEST_CASE(SnapshotHoldsNothingOfTheUnknown, OverviewFixture)
{
    const GameWorldViewer viewer(VIEWER, world);
    const MapPoint unknown = findUnknown();
    Snapshot before(world.getSize());
    before.readAll(viewer);

    unsigned numUnseen = 0, numSeen = 0;
    RTTR_FOREACH_PT(MapPoint, world.getSize())
    {
        const Node& node = before.getNodes()[getIndex(pt)];
        if(viewer.getVisibility(pt) == Visibility::Invisible)
        {
            BOOST_TEST_REQUIRE((node == Node{}));
            BOOST_TEST_REQUIRE(before.getMarks()[getIndex(pt)] == 0u);
            ++numUnseen;
        } else
        {
            BOOST_TEST_REQUIRE((node.sight == Sight::Visible));
            BOOST_TEST_REQUIRE(node.owner == world.getNode(pt).owner);
            ++numSeen;
        }
    }
    BOOST_TEST(numUnseen > 0u);
    BOOST_TEST(numSeen > 0u);
    // The headquarters of the viewer is marked, that of the other player is not
    BOOST_TEST((before.getMarks()[getIndex(world.getPlayer(VIEWER).getHQPos())] & overview::mark::BUILDING) != 0);
    BOOST_TEST(before.getMarks()[getIndex(world.getPlayer(1).getHQPos())] == 0u);

    // What happens there is not noticed
    world.setNO(unknown, new noTree(unknown, 0, 3));
    world.setOwner(unknown, 2);
    world.setPointRoad(unknown, Direction::East, PointRoad::Normal);
    Snapshot after(world.getSize());
    after.readAll(viewer);
    BOOST_TEST((before.getNodes() == after.getNodes()));
    BOOST_TEST((before.getMarks() == after.getMarks()));
    BOOST_TEST(overview::getKnownLand(after.getNodes())[getIndex(unknown)] == overview::UNSEEN_OWNER);

    // The uncovered map of a game that is over shows it
    const std::vector<Node> uncovered = overview::getUncoveredNodes(world);
    BOOST_TEST_REQUIRE(uncovered.size() == after.getNodes().size());
    BOOST_TEST((uncovered[getIndex(unknown)].sight == Sight::Visible));
    BOOST_TEST((uncovered[getIndex(unknown)].growth == Growth::Tree));
    BOOST_TEST(uncovered[getIndex(unknown)].owner == 2u);
}

BOOST_FIXTURE_TEST_CASE(SnapshotFollowsTheKnownInParts, OverviewFixture)
{
    const GameWorldViewer viewer(VIEWER, world);
    const MapPoint pt = world.makeMapPoint(world.getPlayer(VIEWER).getHQPos() + Position(0, 4));
    Snapshot snapshot(world.getSize());
    snapshot.readAll(viewer);
    BOOST_TEST((snapshot.getNodes()[getIndex(pt)].growth == Growth::None));
    world.setNO(pt, new noGranite(GraniteType::One, 1));
    world.setPointRoad(pt, Direction::SouthEast, PointRoad::Normal);
    // 64 rows
    unsigned numCalls = 1;
    while(!snapshot.readRows(viewer, 10))
        ++numCalls;
    BOOST_TEST(numCalls == 7u);
    BOOST_TEST((snapshot.getNodes()[getIndex(pt)].growth == Growth::Granite));
    BOOST_TEST(snapshot.getMarks()[getIndex(pt)] == overview::mark::ROAD_SOUTH_EAST);
    // In the fog it stays as the player saw it last
    world.setVisibility(pt, VIEWER, Visibility::FogOfWar);
    world.destroyNO(pt);
    snapshot.readAll(viewer);
    BOOST_TEST((snapshot.getNodes()[getIndex(pt)].sight == Sight::Fog));
    BOOST_TEST((snapshot.getNodes()[getIndex(pt)].growth == Growth::Granite));
}

// In the small window the buildings of a dense settlement must not hide the ground and the roads
BOOST_AUTO_TEST_CASE(BuildingsStandOutOfFaintRoads)
{
    for(const float pxPerNode : {0.6f, 1.2f, 1.8f})
    {
        const overview::BuildingMark mark = overview::getBuildingMark(pxPerNode);
        BOOST_TEST(mark.size == 1.f);
        BOOST_TEST(mark.rimOpacity == 0.f);
        BOOST_TEST(overview::getRoadOpacity(pxPerNode) < 0.5f);
    }
    // They grow with the map, but never hide more than their node until they are drawn in full
    overview::BuildingMark last = overview::getBuildingMark(1.8f);
    for(const float pxPerNode : {2.2f, 2.8f, 3.4f, 4.f})
    {
        const overview::BuildingMark mark = overview::getBuildingMark(pxPerNode);
        BOOST_TEST(mark.size > last.size);
        BOOST_TEST(mark.size <= pxPerNode);
        BOOST_TEST(mark.size >= 2.f);
        BOOST_TEST(mark.rimOpacity > last.rimOpacity);
        last = mark;
    }
    BOOST_TEST(overview::getRoadOpacity(2.2f) < 0.6f);
    BOOST_TEST(overview::getRoadOpacity(4.f) == 0.9f, boost::test_tools::tolerance(0.001f));
    BOOST_TEST(last.rimOpacity == 1.f, boost::test_tools::tolerance(0.001f));
    BOOST_TEST(overview::getBuildingMark(20.f).size == 6.f, boost::test_tools::tolerance(0.001f));
}

// Switched off, and switched on without the HD ground
BOOST_FIXTURE_TEST_CASE(OriginalMapUnlessThereIsAPicture, OverviewFixture)
{
    const GameWorldViewer viewer(VIEWER, world);
    std::shared_ptr<overview::OverviewMap> map;
    BOOST_TEST(reg::entry(reg::Key::ui_minimap_picture).defaultValue == 1);
    for(const int value : {0, 1})
    {
        reg::set(reg::Key::ui_minimap_picture, value);
        // (as left from before a switch)
        map = std::make_shared<overview::OverviewMap>(viewer);
        BOOST_TEST(!overview::draw(map, viewer, MAP_RECT, {}));
        BOOST_TEST(!map);
    }
}

// Not the original map first and the picture later, and the original one at once with the HD graphics off
BOOST_FIXTURE_TEST_CASE(ThePictureTakesThePlaceFromTheFirstFrame, OverviewFixture)
{
    const rttr::test::LogAccessor logAcc;
    const uiHelper::ShownGround shownGround;
    if(!overview::isShown())
        return;
    const GameWorldViewer viewer(VIEWER, world);
    std::shared_ptr<overview::OverviewMap> map;
    for(unsigned i = 0; i < 2; ++i)
    {
        BOOST_TEST(overview::draw(map, viewer, MAP_RECT, {}));
        hdAssets::setShown(false);
        BOOST_TEST(!overview::draw(map, viewer, MAP_RECT, {}));
        hdAssets::setShown(true);
    }
    reg::set(reg::Key::ui_minimap_picture, 0);
    BOOST_TEST(!overview::draw(map, viewer, MAP_RECT, {}));
}

BOOST_FIXTURE_TEST_CASE(AnotherPlayerGetsANewPicture, OverviewFixture)
{
    const GameWorldViewer viewer(VIEWER, world);
    const GameWorldViewer other(1, world);
    const overview::OverviewMap map(viewer);
    BOOST_TEST(map.isFor(viewer));
    BOOST_TEST(!map.isFor(other));
}

BOOST_FIXTURE_TEST_CASE(SceneNamesTheTerrainsOfTheMap, OverviewFixture)
{
    const overview::SceneSource source = overview::makeSceneSource(world);
    BOOST_TEST(source.scene.width == world.getSize().x);
    BOOST_TEST(source.scene.playerColors.size() == world.getNumPlayers());
    BOOST_TEST_REQUIRE(source.terrainNames.size() == source.scene.terrains.size());
    const auto terrain = world.getNode(MapPoint(0, 0)).t1.value;
    BOOST_TEST_REQUIRE(terrain < source.terrainNames.size());
    BOOST_TEST(!source.terrainNames[terrain].empty());
}

BOOST_AUTO_TEST_CASE(ShrunkTextureIsTheMeanOfItsBlocks)
{
    // 2 x 2 blocks of 2 x 2 pixels (BGRA), the first one with two shades of red
    std::vector<uint8_t> bgra;
    for(unsigned y = 0; y < 4u; ++y)
    {
        for(unsigned x = 0; x < 4u; ++x)
        {
            const uint8_t red = x == 0u && y < 2u ? 100 : 200;
            bgra.insert(bgra.end(), {uint8_t(10), uint8_t(20), red, uint8_t(255)});
        }
    }
    const overview::GroundTexture texture = overview::shrinkTexture(bgra, 4, 2);
    BOOST_TEST(texture.size == 2u);
    const std::vector<uint8_t> expected = {150, 20, 10, 200, 20, 10, 200, 20, 10, 200, 20, 10};
    BOOST_TEST(texture.rgb == expected, boost::test_tools::per_element());
}

BOOST_AUTO_TEST_SUITE_END()
