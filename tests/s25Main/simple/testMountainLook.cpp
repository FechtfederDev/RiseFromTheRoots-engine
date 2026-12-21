// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/LandscapeChoice.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/terrain/MapView.h"
#include "graphicsMod/terrain/MountainLook.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <array>

using graphicsMod::MapIdx;
using graphicsMod::MapLandscape;
using graphicsMod::MapPt;
using graphicsMod::MapTerrain;
using graphicsMod::MapTerrainKind;
using graphicsMod::MapView;
namespace mountainLook = graphicsMod::mountainLook;

namespace {
constexpr uint16_t WIDTH = 16, HEIGHT = 8;
/// Columns of the nodes whose triangles are rock
constexpr uint16_t ROCK_BEGIN = 4, ROCK_END = 12;

MapTerrain makeTerrain(MapTerrainKind kind, uint8_t s2Id)
{
    MapTerrain terrain;
    terrain.kind = kind;
    terrain.s2Id = s2Id;
    return terrain;
}

/// A greenland map: a band of rock (mountain 1) in the middle, the ground given left and right of it
MapView makeView(MapTerrainKind otherKind, uint8_t otherS2Id)
{
    MapView view;
    view.size = MapPt(WIDTH, HEIGHT);
    view.landscapes.push_back(MapLandscape());
    view.terrains.push_back(makeTerrain(MapTerrainKind::Mountain, 0x01));
    view.terrains.push_back(makeTerrain(otherKind, otherS2Id));
    for(uint16_t y = 0; y < HEIGHT; y++)
    {
        for(uint16_t x = 0; x < WIDTH; x++)
        {
            const MapIdx<MapTerrain> t(x >= ROCK_BEGIN && x < ROCK_END ? 0 : 1);
            view.terrain.push_back({{t, t}});
        }
    }
    return view;
}

MapView makeMeadowView()
{
    return makeView(MapTerrainKind::Land, 0x08);
}

unsigned idx(const MapView& view, uint16_t x, uint16_t y)
{
    return view.vertexIdx(MapPt(x, y));
}
} // namespace

BOOST_AUTO_TEST_SUITE(MountainLookSuite)

/// Rock are the triangles of mountain 1 to 4 and the flat mountain, not the land and not the mountain meadow
BOOST_AUTO_TEST_CASE(RockIsTheMountainWithoutTheMeadow)
{
    const MapView view = makeView(MapTerrainKind::Mountain, 0x12);
    const std::vector<bool> rock = mountainLook::getRockTriangles(view);
    BOOST_TEST_REQUIRE(rock.size() == view.terrain.size() * 2u);
    BOOST_TEST(rock[idx(view, 8, 3) * 2]);
    BOOST_TEST(rock[idx(view, 8, 3) * 2 + 1]);
    BOOST_TEST(!rock[idx(view, 1, 3) * 2]);
}

/// The stones and the grass of the foot lie on the land next to the rock, fading away from it; none deep in the rock,
/// none far out on the land
BOOST_AUTO_TEST_CASE(FootOnTheLandNextToTheRock)
{
    const MapView view = makeMeadowView();
    const std::vector<float> closeness = mountainLook::getFootCloseness(view, mountainLook::getRockTriangles(view));
    BOOST_TEST_REQUIRE(closeness.size() == static_cast<size_t>(WIDTH) * HEIGHT);
    for(uint16_t y = 0; y < HEIGHT; y++)
    {
        BOOST_TEST(closeness[idx(view, 8, y)] == 0.f);
        BOOST_TEST(closeness[idx(view, 0, y)] == 0.f);
        // (away from the rock towards the west: not closer)
        for(uint16_t x = 1; x <= ROCK_BEGIN; x++)
            BOOST_TEST(closeness[idx(view, x - 1, y)] <= closeness[idx(view, x, y)]);
    }
    BOOST_TEST(*std::max_element(closeness.begin(), closeness.end()) == 1.f);
    BOOST_TEST(mountainLook::getFootStones(0.f) == 0.f);
    BOOST_TEST(mountainLook::getFootStones(1.f) > mountainLook::getFootStones(0.5f));
    BOOST_TEST(mountainLook::getFootGrass(1.f) < 1.f);
    BOOST_TEST(mountainLook::getFootStoneSize(1.f) > mountainLook::getFootStoneSize(0.f));
}

/// The mountain meadow has rock in its texture: no seam towards it (no stones, no tufts, no wider border)
BOOST_AUTO_TEST_CASE(NoSeamTowardsTheMountainMeadow)
{
    const MapView view = makeView(MapTerrainKind::Mountain, 0x12);
    const std::vector<bool> rock = mountainLook::getRockTriangles(view);
    const std::vector<float> closeness = mountainLook::getFootCloseness(view, rock);
    BOOST_TEST(std::all_of(closeness.begin(), closeness.end(), [](float c) { return c == 0.f; }));
    const std::vector<float> border = mountainLook::getBorder(view, rock);
    BOOST_TEST(std::all_of(border.begin(), border.end(), [](float b) { return b == 0.f; }));
    const std::vector<bool> side = mountainLook::getRockSide(view, rock);
    BOOST_TEST(std::none_of(side.begin(), side.end(), [](bool s) { return s; }));
}

/// Tufts grow up the rock only on the rock next to its foot
BOOST_AUTO_TEST_CASE(TuftsOnTheRockNextToTheFoot)
{
    const MapView view = makeMeadowView();
    const std::vector<bool> rock = mountainLook::getRockTriangles(view);
    const std::vector<bool> side = mountainLook::getRockSide(view, rock);
    const std::vector<float> closeness = mountainLook::getFootCloseness(view, rock);
    BOOST_TEST(std::any_of(side.begin(), side.end(), [](bool s) { return s; }));
    for(uint16_t y = 0; y < HEIGHT; y++)
    {
        BOOST_TEST(!side[idx(view, 8, y)]);
        for(uint16_t x = 0; x < WIDTH; x++)
        {
            // (on the rock: no land around it, so not on the foot)
            if(side[idx(view, x, y)])
                BOOST_TEST(closeness[idx(view, x, y)] == 0.f);
        }
    }
}

/// The material fades out at ground the rock keeps its edges against (lava, water) and stays full towards the land
BOOST_AUTO_TEST_CASE(MaterialFadesAtTheLavaOnly)
{
    const MapView meadow = makeMeadowView();
    const std::vector<float> full = mountainLook::getMaterialStrength(meadow, mountainLook::getRockTriangles(meadow));
    BOOST_TEST(std::all_of(full.begin(), full.end(), [](float s) { return s == 1.f; }));

    const MapView lava = makeView(MapTerrainKind::Lava, 0x03);
    const std::vector<bool> rock = mountainLook::getRockTriangles(lava);
    const std::vector<float> strength = mountainLook::getMaterialStrength(lava, rock);
    BOOST_TEST(*std::min_element(strength.begin(), strength.end()) == 0.f);
    for(uint16_t y = 0; y < HEIGHT; y++)
        BOOST_TEST(strength[idx(lava, 8, y)] == 1.f);
    // (the lava counts as rock for the edge zone: the foot gets darker towards the land only)
    const std::vector<float> share = mountainLook::getMaterialShare(lava, rock);
    BOOST_TEST(std::all_of(share.begin(), share.end(), [](float s) { return s == 1.f; }));
    const std::vector<float> meadowShare =
      mountainLook::getMaterialShare(meadow, mountainLook::getRockTriangles(meadow));
    BOOST_TEST(*std::min_element(meadowShare.begin(), meadowShare.end()) == 0.f);
    // (no dark foot towards the mountain meadow either: it has rock of its own)
    const MapView mountainMeadow = makeView(MapTerrainKind::Mountain, 0x12);
    const std::vector<float> mountainMeadowShare =
      mountainLook::getMaterialShare(mountainMeadow, mountainLook::getRockTriangles(mountainMeadow));
    BOOST_TEST(std::all_of(mountainMeadowShare.begin(), mountainMeadowShare.end(), [](float s) { return s == 1.f; }));
}

BOOST_AUTO_TEST_CASE(StagesGrowInStrengthAndCalmTheSlopeLight)
{
    // Off and the seam alone: no material, the slope light as it is
    for(unsigned stage = 0; stage <= 1; stage++)
    {
        const mountainLook::Material m = mountainLook::getMaterial(stage);
        BOOST_TEST(m.strength == 0.f);
        BOOST_TEST(m.contrast == 1.f);
        BOOST_TEST(m.tint == 0.f);
    }
    // Medium to very strong: each stronger, with a calmer slope light
    for(unsigned stage = 2; stage <= 4; stage++)
    {
        const mountainLook::Material m = mountainLook::getMaterial(stage);
        BOOST_TEST(m.strength == static_cast<float>(stage - 1));
        BOOST_TEST(m.contrast < 1.f);
        BOOST_TEST(m.tint > 0.f);
        if(stage > 2)
            BOOST_TEST(m.contrast < mountainLook::getMaterial(stage - 1).contrast);
    }
    // The strong slope light: the material strong, more contrast than the original
    const mountainLook::Material light = mountainLook::getMaterial(mountainLook::MAX_STAGE);
    BOOST_TEST(light.strength == mountainLook::getMaterial(3).strength);
    BOOST_TEST(light.contrast > 1.f);
    // (stages above the last as the last)
    BOOST_TEST(mountainLook::getMaterial(mountainLook::MAX_STAGE + 1).contrast == light.contrast);
}

/// The automatic value shows the material on the snowy mountains and only the seam on the green and the wasteland ones;
/// a landscape out of range counts as greenland
BOOST_AUTO_TEST_CASE(AutomaticStageByLandscape)
{
    BOOST_TEST(mountainLook::getAutoStage(0) == 1u);
    BOOST_TEST(mountainLook::getAutoStage(1) == 1u);
    BOOST_TEST(mountainLook::getAutoStage(2) == 2u);
    BOOST_TEST(mountainLook::getAutoStage(7) == mountainLook::getAutoStage(0));
    for(unsigned landscape = 0; landscape < 3; landscape++)
        BOOST_TEST(mountainLook::getAutoStage(landscape) <= mountainLook::MAX_STAGE);
}

/// The automatic value is the accepted default: in a game the green and the wasteland mountains get the seam without
/// the material, the snowy ones the material; outside of a game the greenland counts
BOOST_AUTO_TEST_CASE(AcceptedDefaultByLandscape)
{
    namespace reg = graphicsMod::reg;
    namespace landscapeChoice = graphicsMod::landscapeChoice;
    reg::resetToDefaults();
    const reg::Entry& entry = reg::entry(reg::Key::mountain_look);
    BOOST_TEST((entry.status == reg::Status::Accepted));
    BOOST_TEST(entry.defaultValue == static_cast<int>(mountainLook::AUTO_VALUE));
    landscapeChoice::leaveGame();
    BOOST_TEST(mountainLook::getStage() == 1u);
    const std::array<bool, 3> hasMaterial = {false, false, true};
    for(unsigned landscape = 0; landscape < hasMaterial.size(); landscape++)
    {
        landscapeChoice::enterGame(landscape);
        BOOST_TEST(mountainLook::hasSeam());
        BOOST_TEST(mountainLook::hasMaterial() == hasMaterial[landscape]);
    }
    landscapeChoice::leaveGame();
}

BOOST_AUTO_TEST_SUITE_END()
