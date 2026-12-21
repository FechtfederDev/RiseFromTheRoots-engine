// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlslInterface.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/farview/FarViewMapTable.h"
#include "graphicsMod/farview/FarViewMilitary.h"
#include "graphicsMod/farview/FarViewMilitaryPlan.h"
#include "graphicsMod/farview/FarViewMilitaryZones.h"
#include "graphicsMod/farview/FarViewOverlay.h"
#include "graphicsMod/farview/FarViewReachPulse.h"
#include "helpers/EnumRange.h"
#include "gameTypes/MapTypes.h"
#include "gameData/MapConsts.h"
#include "gameData/MaxPlayers.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace farView = graphicsMod::farView;
namespace overlay = graphicsMod::farView::overlay;
namespace militaryPlan = graphicsMod::farView::militaryPlan;
namespace mapTable = graphicsMod::farView::mapTable;
namespace reachPulse = graphicsMod::farView::reachPulse;

namespace {
farView::BuildingFacts makeFortress(unsigned soldiers)
{
    farView::BuildingFacts facts;
    facts.kind = farView::BuildingFacts::Kind::Military;
    facts.soldiersByRank = {soldiers, 0, 0, 0, 0};
    return facts;
}
} // namespace

BOOST_AUTO_TEST_SUITE(FarViewOverlaySuite)

BOOST_AUTO_TEST_CASE(OverlayHoldsAtMostItsSpots)
{
    overlay::begin();
    for(unsigned i = 0; i < overlay::MAX_FRAME_SPOTS + 5; i++)
        overlay::add(farView::Spot{0.f, 0.f, 1.f, 1.f, 0u});
    BOOST_TEST(overlay::getSpots().size() == overlay::MAX_FRAME_SPOTS);
    overlay::begin();
    BOOST_TEST(overlay::getSpots().empty());
}

BOOST_AUTO_TEST_CASE(AFewSpotsLieInOneTileOfTheWholeScreen)
{
    const std::vector<farView::Spot> spots = {farView::Spot{100.f, 100.f, 50.f, 1.f, 0u},
                                              farView::Spot{900.f, 500.f, 50.f, 1.f, 0u}};
    const overlay::Screen screen{{0.f, 0.f}, {1.f, 1.f}, 1280, 800, DrawPoint(0, 0)};
    const std::vector<overlay::Tile> tiles = overlay::getTiles(spots, screen);
    BOOST_TEST_REQUIRE(tiles.size() == 1u);
    BOOST_TEST(tiles[0].x0 == 0u);
    BOOST_TEST(tiles[0].y0 == 0u);
    BOOST_TEST(tiles[0].x1 == 1280u);
    BOOST_TEST(tiles[0].y1 == 800u);
    BOOST_TEST_REQUIRE(tiles[0].spots.size() == 2u);
    BOOST_TEST(tiles[0].spots[0] == &spots[0]);
    BOOST_TEST(tiles[0].spots[1] == &spots[1]);
}

BOOST_AUTO_TEST_CASE(MoreSpotsThanTheShaderHoldsAreAllDrawnInTiles)
{
    // Spots of buildings all over a screen at a far zoom (two pixels of the map per pixel, the map upside down as the
    // matrices of the world view give it), moved by an offset: far more than the shader holds at once
    std::vector<farView::Spot> spots;
    for(unsigned i = 0; i < 3u * overlay::MAX_SPOTS; i++)
        spots.push_back(farView::Spot{static_cast<float>((i * 211u) % 3840u), static_cast<float>((i * 137u) % 2160u),
                                      112.f, 1.f, 0u});
    spots.push_back(farView::Spot{1900.f, 1000.f, 4.f, 0.5f, 0u, farView::SpotKind::Band});
    const overlay::Screen screen{{-40.f, 2160.f - 20.f}, {2.f, -2.f}, 1920, 1080, DrawPoint(-40, -20)};
    const std::vector<overlay::Tile> tiles = overlay::getTiles(spots, screen);
    BOOST_TEST(tiles.size() > 1u);
    std::vector<bool> drawn(spots.size(), false);
    unsigned area = 0;
    for(const overlay::Tile& tile : tiles)
    {
        BOOST_TEST(tile.spots.size() <= overlay::MAX_SPOTS);
        // Even edges: a block of 2 x 2 pixels never lies in two tiles
        BOOST_TEST(tile.x0 % 2u == 0u);
        BOOST_TEST(tile.y0 % 2u == 0u);
        area += (tile.x1 - tile.x0) * (tile.y1 - tile.y0);
        for(const farView::Spot* spot : tile.spots)
            drawn[static_cast<size_t>(spot - spots.data())] = true;
        // Every spot reaching into the middle of the tile is there, in the order of the spots
        const float x = -40.f + 2.f * static_cast<float>(tile.x0 + tile.x1) / 2.f;
        const float y = 2140.f - 2.f * static_cast<float>(tile.y0 + tile.y1) / 2.f;
        const farView::Spot* last = nullptr;
        for(const farView::Spot& spot : spots)
        {
            const auto extent = overlay::getExtent(spot);
            if(std::abs(spot.x - 40.f - x) < extent[0] && std::abs(spot.y - 20.f - y) < extent[1])
            {
                const auto it = std::find(tile.spots.begin(), tile.spots.end(), &spot);
                BOOST_TEST_REQUIRE((it != tile.spots.end()));
                BOOST_TEST((last == nullptr || *it > last));
                last = *it;
            }
        }
    }
    // The tiles cover the screen once
    BOOST_TEST(area == 1920u * 1080u);
    // None of the spots on the screen is dropped
    for(size_t i = 0; i < spots.size(); i++)
    {
        const float sx = (spots[i].x - 40.f + 40.f) / 2.f, sy = (2140.f - (spots[i].y - 20.f)) / 2.f;
        if(sx >= 0.f && sx < 1920.f && sy >= 0.f && sy < 1080.f)
            BOOST_TEST(drawn[i]);
    }
}

BOOST_AUTO_TEST_CASE(NodeDistanceCountsTheStepsOfTheGame)
{
    // A step along a row is 56 pixels, one to a neighbour in the next row 28 across and 28 down: each counts one
    BOOST_TEST(overlay::getNodeDistance(0.f, 0.f) == 0.f);
    BOOST_TEST(overlay::getNodeDistance(56.f * 13.f, 0.f) == 13.f);
    BOOST_TEST(overlay::getNodeDistance(28.f * 13.f, 28.f * 13.f) == 13.f);
    BOOST_TEST(overlay::getNodeDistance(0.f, -28.f * 13.f) == 13.f);
    // Straight down two rows and back along one is two steps, not more
    BOOST_TEST(overlay::getNodeDistance(0.f, 56.f) == 2.f);
    BOOST_TEST(overlay::getNodeDistance(-56.f * 3.f, 28.f) == overlay::getNodeDistance(56.f * 3.f, 28.f));
}

BOOST_AUTO_TEST_CASE(TheBandOfACatapultHoldsTheNodesItThrowsAt)
{
    // The catapult throws at buildings fewer than 14 nodes away, none further
    for(const auto& [dx, dy] : {std::pair(56.f, 0.f), std::pair(28.f, 28.f), std::pair(-28.f, -28.f)})
    {
        BOOST_TEST(overlay::getNodeDistance(dx * 13.f, dy * 13.f) < militaryPlan::CATAPULT_REACH_NODES);
        BOOST_TEST(overlay::getNodeDistance(dx * 14.f, dy * 14.f) > militaryPlan::CATAPULT_REACH_NODES);
    }
    farView::BuildingFacts catapult;
    catapult.kind = farView::BuildingFacts::Kind::Catapult;
    const militaryPlan::PlanRenderer renderer(militaryPlan::Params{1.f, 0.2f, 1.f});
    const auto spots = renderer.getSpots(catapult);
    BOOST_TEST_REQUIRE(spots.size() == 1u);
    BOOST_TEST((spots[0].kind == farView::SpotKind::Band));
    BOOST_TEST(spots[0].radius == militaryPlan::CATAPULT_REACH_NODES);
    BOOST_TEST(spots[0].strength == 0.2f);
}

BOOST_AUTO_TEST_CASE(TheGlowUnderAMilitaryBuildingGrowsWithThePowerOfItsTroops)
{
    const militaryPlan::PlanRenderer renderer(militaryPlan::Params{1.f, 0.2f, 1.f});
    BOOST_TEST(renderer.getSpots(makeFortress(0)).empty());
    const auto weak = renderer.getSpots(makeFortress(1));
    farView::BuildingFacts generals = makeFortress(0);
    generals.soldiersByRank = {0, 0, 0, 0, 9};
    const auto strong = renderer.getSpots(generals);
    BOOST_TEST_REQUIRE(weak.size() == 1u);
    BOOST_TEST_REQUIRE(strong.size() == 1u);
    BOOST_TEST((weak[0].kind == farView::SpotKind::Round));
    BOOST_TEST(weak[0].strength > 0.f);
    BOOST_TEST(strong[0].strength > weak[0].strength);
    BOOST_TEST(strong[0].radius > weak[0].radius);
    // White, and off with the setting at 0
    BOOST_TEST((strong[0].color & 0xFFFFFFu) == 0xFFFFFFu);
    BOOST_TEST(militaryPlan::PlanRenderer(militaryPlan::Params{0.f, 0.2f, 1.f}).getSpots(generals).empty());
    // Other buildings get nothing
    farView::BuildingFacts workshop;
    BOOST_TEST(renderer.getSpots(workshop).empty());
}

BOOST_AUTO_TEST_CASE(TheCircleOfTheMapTableTakesThePowerOfTheTroops)
{
    militaryPlan::Params params{1.f, 0.2f, 1.f};
    params.hasRuneCircle = true;
    const militaryPlan::PlanRenderer renderer(params);
    BOOST_TEST(renderer.getSpots(makeFortress(0)).empty());
    farView::BuildingFacts generals = makeFortress(0);
    generals.soldiersByRank = {0, 0, 0, 0, 9};
    const auto weak = renderer.getSpots(makeFortress(1));
    const auto strong = renderer.getSpots(generals);
    BOOST_TEST_REQUIRE(weak.size() == 1u);
    BOOST_TEST_REQUIRE(strong.size() == 1u);
    BOOST_TEST((strong[0].kind == farView::SpotKind::RuneCircle));
    // The strength is the power itself, the size that of the plain light
    BOOST_TEST(strong[0].strength == farView::getMilitaryStrength(generals.soldiersByRank));
    BOOST_TEST(weak[0].strength < strong[0].strength);
    const float plain = militaryPlan::PlanRenderer(militaryPlan::Params{1.f, 0.2f, 1.f}).getSpots(generals)[0].radius;
    BOOST_TEST(std::floor(strong[0].radius) == std::floor(plain));
    // The phase of the pulse is the fraction of the radius
    generals.pulsePhase = 0.25f;
    const float withPhase = renderer.getSpots(generals)[0].radius;
    BOOST_TEST(std::floor(withPhase) == std::floor(plain));
    BOOST_TEST(withPhase - std::floor(withPhase) == 0.25f, boost::test_tools::tolerance(0.01f));
}

BOOST_AUTO_TEST_CASE(AHeadquartersHasTheCircleOfAFullFortressWithWhatRisesInTheColourOfItsOwner)
{
    militaryPlan::Params params{1.f, 0.2f, 1.f};
    params.hasRuneCircle = true;
    params.hasNationOrnament = true;
    farView::BuildingFacts fortress = makeFortress(0);
    fortress.soldiersByRank = {0, 0, 0, 0, 9};
    fortress.size = BuildingQuality::Castle;
    fortress.pulsePhase = 0.25f;
    farView::BuildingFacts headquarters = fortress;
    headquarters.kind = farView::BuildingFacts::Kind::Headquarters;
    headquarters.color = 0xFF102030u;
    // Whatever soldiers it holds: the facts of a headquarters tell nothing of them
    headquarters.soldiersByRank = {};
    const auto circleOf = [&params](const farView::BuildingFacts& building) {
        const auto spots = militaryPlan::PlanRenderer(params).getSpots(building);
        BOOST_TEST_REQUIRE(spots.size() == 1u);
        return spots[0];
    };
    const farView::Spot full = circleOf(fortress);
    const farView::Spot circle = circleOf(headquarters);
    BOOST_TEST((circle.kind == full.kind));
    BOOST_TEST(circle.x == full.x);
    BOOST_TEST(circle.y == full.y);
    BOOST_TEST(circle.radius == full.radius);
    BOOST_TEST(circle.strength == full.strength);
    // Its ground stays bronze as that of the fortress, what rises is in the colour of the owner
    BOOST_TEST(!full.risesInColor);
    BOOST_TEST(circle.risesInColor);
    BOOST_TEST(circle.color == headquarters.color);
    // The shader tells them apart by the kind, the circle reaches as far
    BOOST_TEST(overlay::getShaderKind(full) == static_cast<unsigned>(full.kind));
    BOOST_TEST(overlay::getShaderKind(circle) == static_cast<unsigned>(full.kind) + overlay::KIND_RISES_IN_COLOR);
    BOOST_TEST(overlay::getExtent(circle) == overlay::getExtent(full), boost::test_tools::per_element());
    // Without the circle the plain light of a full fortress, with the glow off nothing
    params.hasRuneCircle = false;
    BOOST_TEST(circleOf(headquarters).strength == circleOf(fortress).strength);
    BOOST_TEST(!circleOf(headquarters).risesInColor);
    params.glow = 0.f;
    BOOST_TEST(militaryPlan::PlanRenderer(params).getSpots(headquarters).empty());
}

BOOST_AUTO_TEST_CASE(TheCircleLiesInTheMiddleOfTheGroundOfItsBuilding)
{
    militaryPlan::Params params{1.f, 0.2f, 1.f};
    params.hasRuneCircle = true;
    farView::BuildingFacts fortress = makeFortress(1);
    fortress.x = 100.f;
    fortress.y = 200.f;
    fortress.size = BuildingQuality::Castle;
    farView::BuildingFacts hut = fortress;
    hut.size = BuildingQuality::Hut;
    // The circle and the plain light round the middle of the ground behind the foot, whatever the power
    for(const bool isTable : {true, false})
    {
        params.hasRuneCircle = isTable;
        const militaryPlan::PlanRenderer renderer(params);
        for(const farView::BuildingFacts& building : {fortress, hut})
        {
            const PointF middle =
              PointF(building.x, building.y) + militaryPlan::getGroundMiddle(building.size, building.nation);
            const farView::Spot spot = renderer.getSpots(building).at(0);
            BOOST_TEST(spot.x == middle.x);
            BOOST_TEST(spot.y == middle.y);
        }
    }
}

BOOST_AUTO_TEST_CASE(AsMuchOfTheCircleShowsInFrontOfABuildingAsBehindIt)
{
    // The barracks of the Romans: the ground it stands on reaches 13 pixels in front of the foot and 11 behind it (its
    // left and right corner 0 and 2 above the foot, measured on the picture of the original). The circle once lay 6
    // pixels behind the foot and showed far more of itself behind the barracks than in front of it.
    const PointF barracks = militaryPlan::getGroundMiddle(BuildingQuality::Hut, Nation::Romans);
    constexpr float front = 13.f;
    constexpr float back = -11.f;
    BOOST_TEST(std::abs((front - barracks.y) - (barracks.y - back)) <= 2.f);
    for(const Nation nation : helpers::enumRange<Nation>())
    {
        // A hut stands on its node: the middle of its ground near the foot
        const PointF hut = militaryPlan::getGroundMiddle(BuildingQuality::Hut, nation);
        BOOST_TEST(std::abs(hut.y) <= 3.f);
        // A castle covers the nodes west of its own and its walls reach further west: its middle lies west of a hut
        const PointF castle = militaryPlan::getGroundMiddle(BuildingQuality::Castle, nation);
        BOOST_TEST(castle.x < hut.x - 8.f);
        // The mines and flags of the plan as huts
        BOOST_TEST(militaryPlan::getGroundMiddle(BuildingQuality::Mine, nation).y == hut.y);
    }
    // Each nation builds otherwise: the middle follows its pictures
    BOOST_TEST(militaryPlan::getGroundMiddle(BuildingQuality::Hut, Nation::Africans).x
               != militaryPlan::getGroundMiddle(BuildingQuality::Hut, Nation::Vikings).x);
}

BOOST_AUTO_TEST_CASE(TheCircleBearsTheOrnamentOfTheNationOfItsBuilding)
{
    militaryPlan::Params params{1.f, 0.2f, 1.f};
    params.hasRuneCircle = true;
    params.hasNationOrnament = true;
    farView::BuildingFacts building = makeFortress(3);
    const auto kindOf = [&building](const militaryPlan::Params& p, const Nation nation) {
        building.nation = nation;
        return militaryPlan::PlanRenderer(p).getSpots(building).at(0).kind;
    };
    // Each nation its own, the ticks of the circle are those of the Vikings
    BOOST_TEST((kindOf(params, Nation::Romans) == farView::SpotKind::CircleMeander));
    BOOST_TEST((kindOf(params, Nation::Vikings) == farView::SpotKind::RuneCircle));
    BOOST_TEST((kindOf(params, Nation::Africans) == farView::SpotKind::CircleZigzag));
    BOOST_TEST((kindOf(params, Nation::Japanese) == farView::SpotKind::CircleWaves));
    BOOST_TEST((kindOf(params, Nation::Babylonians) == farView::SpotKind::CircleRosettes));
    // The ornament tells nothing else: the same size, phase and power as the ticks (the place follows the pictures of
    // the nation, see AsMuchOfTheCircleShowsInFrontOfABuildingAsBehindIt)
    const farView::Spot ornament = militaryPlan::PlanRenderer(params).getSpots(building).at(0);
    building.nation = Nation::Vikings;
    const farView::Spot ticks = militaryPlan::PlanRenderer(params).getSpots(building).at(0);
    BOOST_TEST(ornament.radius == ticks.radius);
    BOOST_TEST(ornament.strength == ticks.strength);
    BOOST_TEST(ornament.color == ticks.color);
    // Without the setting the ticks for all
    params.hasNationOrnament = false;
    for(const Nation nation : helpers::enumRange<Nation>())
        BOOST_TEST((kindOf(params, nation) == farView::SpotKind::RuneCircle));
    // A circle with an ornament reaches as far as one with ticks
    const auto extent = overlay::getExtent(ticks);
    for(const farView::SpotKind kind : {farView::SpotKind::CircleMeander, farView::SpotKind::CircleZigzag,
                                        farView::SpotKind::CircleWaves, farView::SpotKind::CircleRosettes})
    {
        farView::Spot spot = ticks;
        spot.kind = kind;
        BOOST_TEST((overlay::getExtent(spot) == extent));
    }
}

BOOST_AUTO_TEST_CASE(FarAwayTheOrnamentLeavesOnlyThePlainRings)
{
    // A weak circle (a node and a fifth): near all of its ornament, far away none of it
    const float weak = 1.2f * farView::NODE_WIDTH;
    const float strong = 3.f * farView::NODE_WIDTH;
    BOOST_TEST(mapTable::getOrnamentShare(weak, 2.f) == 1.f);
    BOOST_TEST(mapTable::getOrnamentShare(weak, 3.f) == 1.f);
    BOOST_TEST(mapTable::getOrnamentShare(weak, 0.5f) == 0.f);
    // It fades with the zoom, a larger circle keeps it further out
    BOOST_TEST(mapTable::getOrnamentShare(weak, 1.f) > 0.f);
    BOOST_TEST(mapTable::getOrnamentShare(weak, 1.f) < 1.f);
    BOOST_TEST(mapTable::getOrnamentShare(strong, 1.f) == 1.f);
    BOOST_TEST(mapTable::getOrnamentShare(strong, 0.5f) > mapTable::getOrnamentShare(weak, 0.5f));
    // The shader fades it as far: none below the band of its first constant, all from the second
    const glslTest::Interface fs =
      glslTest::parse(graphicsMod::glsl::Source("maplook/MapLook.colour.frag.glsl").text());
    BOOST_TEST(fs.uniforms.at("fvRuneNation").type == "float");
    const auto band = static_cast<float>(fs.constants.at("FV_RUNE_RING") - fs.constants.at("FV_RUNE_INNER"));
    const auto from = static_cast<float>(fs.constants.at("FV_ORNAMENT_LOD_FROM_PX"));
    const auto full = static_cast<float>(fs.constants.at("FV_ORNAMENT_LOD_FULL_PX"));
    BOOST_TEST(mapTable::getOrnamentShare(weak, from / (band * weak)) == 0.f, boost::test_tools::tolerance(1e-4f));
    BOOST_TEST(mapTable::getOrnamentShare(weak, full / (band * weak)) == 1.f, boost::test_tools::tolerance(1e-4f));
    BOOST_TEST(mapTable::getOrnamentShare(weak, (from + full) / (2.f * band * weak)) == 0.5f,
               boost::test_tools::tolerance(1e-4f));
}

BOOST_AUTO_TEST_CASE(OnlyAStrongCircleRisesAndSendsUpMotes)
{
    mapTable::Params params{true, 1.f, 5.f, 2.5f};
    params.risePx = 10.f;
    params.motes = 8;
    const auto powerOf = [](const std::array<unsigned, farView::NUM_RANKS>& troops) {
        return farView::getMilitaryStrength(troops);
    };
    // A single private, a tower of privates and a fortress full of them stay on the ground
    for(const float power : {powerOf({1, 0, 0, 0, 0}), powerOf({6, 0, 0, 0, 0}), powerOf({9, 0, 0, 0, 0})})
    {
        BOOST_TEST(mapTable::getRiseShare(power) == 0.f);
        BOOST_TEST(mapTable::getRisePx(params, power) == 0.f);
        BOOST_TEST(mapTable::getMotes(params, power) == 0.f);
    }
    // Strong troops rise all of the height with all of the motes, those between a part of it
    const float strong = powerOf({0, 0, 0, 0, 9});
    BOOST_TEST(mapTable::getRisePx(params, strong) == 10.f);
    BOOST_TEST(mapTable::getMotes(params, strong) == 8.f);
    const float middle = powerOf({0, 9, 0, 0, 0});
    BOOST_TEST(mapTable::getRisePx(params, middle) > 0.f);
    BOOST_TEST(mapTable::getRisePx(params, middle) < 10.f);
    // Off with the settings at 0, never beyond the most
    BOOST_TEST(mapTable::getRisePx(mapTable::Params{true, 1.f, 5.f, 2.5f}, strong) == 0.f);
    BOOST_TEST(mapTable::getMotes(mapTable::Params{true, 1.f, 5.f, 2.5f}, strong) == 0.f);
    params.risePx = 1000.f;
    params.motes = 1000;
    BOOST_TEST(mapTable::getRisePx(params, strong) == mapTable::MAX_RISE_PX);
    BOOST_TEST(mapTable::getMotes(params, strong) == static_cast<float>(mapTable::MAX_MOTES));
    // The shader rises from the same powers on, loops over as many motes and they stay within the reach of the spot
    const glslTest::Interface fs =
      glslTest::parse(graphicsMod::glsl::Source("maplook/MapLook.colour.frag.glsl").text());
    BOOST_TEST(fs.uniforms.at("fvRuneRise").type == "vec2");
    BOOST_TEST(mapTable::getRiseShare(static_cast<float>(fs.constants.at("FV_RUNE_STRONG_FROM"))) == 0.f);
    BOOST_TEST(mapTable::getRiseShare(static_cast<float>(fs.constants.at("FV_RUNE_STRONG_FULL"))) == 1.f);
    BOOST_TEST(fs.constants.at("FV_RUNE_MOTES") == static_cast<double>(mapTable::MAX_MOTES));
    const auto rise = static_cast<float>(fs.constants.at("FV_RUNE_RISE"));
    BOOST_TEST(mapTable::MAX_RISE_PX < rise);
    for(const float radius : {1.2f * farView::NODE_WIDTH, 3.f * farView::NODE_WIDTH})
    {
        const farView::Spot circle{0.f, 0.f, radius, 1.f, 0u, farView::SpotKind::CircleMeander};
        const float top =
          static_cast<float>(fs.constants.at("FV_RUNE_RING") / fs.constants.at("FV_RUNE_FLAT")) * radius + rise;
        BOOST_TEST(overlay::getExtent(circle)[1] >= top);
    }
}

BOOST_AUTO_TEST_CASE(TheStrongerCircleLoopsFaster)
{
    const mapTable::Params params{true, 1.f, 5.f, 2.5f};
    BOOST_TEST(mapTable::hasRuneCircle(params));
    BOOST_TEST(!mapTable::hasRuneCircle(mapTable::Params{false, 1.f, 5.f, 2.5f}));
    BOOST_TEST(!mapTable::hasRuneCircle(mapTable::Params{true, 0.f, 5.f, 2.5f}));
    BOOST_TEST(mapTable::getLoopSeconds(params, 0.f) == 5.f);
    BOOST_TEST(mapTable::getLoopSeconds(params, 1.f) == 2.5f);
    BOOST_TEST(mapTable::getLoopSeconds(params, 0.5f) < mapTable::getLoopSeconds(params, 0.25f));
}

BOOST_AUTO_TEST_CASE(OnTheMapTableTheOwnBorderIsStrongThoseOfOthersDashed)
{
    mapTable::Params params{true, 1.f, 5.f, 2.5f};
    params.hasBorders = true;
    // Viewer 1 owns the boundary stones with 2 (the player number plus one)
    BOOST_TEST(!mapTable::isDashedBorder(params, 1, 2));
    BOOST_TEST(mapTable::isDashedBorder(params, 1, 1));
    BOOST_TEST(mapTable::isDashedBorder(params, 1, 3));
    BOOST_TEST(mapTable::getBorderGain(params) > 1.f);
    // Off, or not on the map table: every border as before
    for(const bool isShown : {false, true})
    {
        mapTable::Params plain = params;
        plain.isShown = isShown;
        plain.hasBorders = !isShown;
        BOOST_TEST(!mapTable::isDashedBorder(plain, 1, 3));
        BOOST_TEST(mapTable::getBorderGain(plain) == 1.f);
    }
}

BOOST_AUTO_TEST_CASE(TheReachOfACatapultIsARimWithTheSwitch)
{
    farView::BuildingFacts catapult;
    catapult.kind = farView::BuildingFacts::Kind::Catapult;
    militaryPlan::Params params{1.f, 0.2f, 1.f};
    params.hasBandRim = true;
    const auto rim = militaryPlan::PlanRenderer(params).getSpots(catapult);
    const auto band = militaryPlan::PlanRenderer(militaryPlan::Params{1.f, 0.2f, 1.f}).getSpots(catapult);
    BOOST_TEST_REQUIRE(rim.size() == 1u);
    BOOST_TEST_REQUIRE(band.size() == 1u);
    BOOST_TEST((rim[0].kind == farView::SpotKind::BandRim));
    BOOST_TEST((band[0].kind == farView::SpotKind::Band));
    // The same reach and opacity, only drawn as a rim
    BOOST_TEST(rim[0].radius == band[0].radius);
    BOOST_TEST(rim[0].strength == band[0].strength);
}

BOOST_AUTO_TEST_CASE(TheRimOfACatapultPulsesWithAStrengthOfThePulse)
{
    farView::BuildingFacts catapult;
    catapult.kind = farView::BuildingFacts::Kind::Catapult;
    catapult.pulsePhase = 0.25f;
    militaryPlan::Params params{1.f, 0.2f, 1.f};
    params.hasBandRim = true;
    params.pulse = reachPulse::Params{1.5f, 3.5f};
    const auto pulsing = militaryPlan::PlanRenderer(params).getSpots(catapult);
    BOOST_TEST_REQUIRE(pulsing.size() == 1u);
    BOOST_TEST((pulsing[0].kind == farView::SpotKind::BandPulse));
    BOOST_TEST(pulsing[0].radius == militaryPlan::CATAPULT_REACH_NODES);
    // The strength in whole percent, the phase as the fraction
    BOOST_TEST(std::floor(pulsing[0].strength) == 150.f);
    BOOST_TEST(pulsing[0].strength - 150.f == 0.25f, boost::test_tools::tolerance(0.002f));
    // The same reach as the rim, only as wide a hull on the screen
    const auto rim = militaryPlan::PlanRenderer(militaryPlan::Params{1.f, 0.2f, 1.f, false, true}).getSpots(catapult);
    BOOST_TEST_REQUIRE(rim.size() == 1u);
    BOOST_TEST(overlay::getExtent(pulsing[0]) == overlay::getExtent(rim[0]), boost::test_tools::per_element());
    // Without a strength the rim of a front line, without the rim the band: no pulse
    params.pulse.strength = 0.f;
    BOOST_TEST((militaryPlan::PlanRenderer(params).getSpots(catapult)[0].kind == farView::SpotKind::BandRim));
    params.pulse.strength = 1.f;
    params.hasBandRim = false;
    BOOST_TEST((militaryPlan::PlanRenderer(params).getSpots(catapult)[0].kind == farView::SpotKind::Band));
    BOOST_TEST(!reachPulse::isShown(params.pulse, false));
    BOOST_TEST(reachPulse::isShown(params.pulse, true));
}

BOOST_AUTO_TEST_CASE(AllCatapultsPulseTogetherOnceALoop)
{
    const reachPulse::Params params{1.f, 4.f};
    BOOST_TEST(reachPulse::getPhase(params, 0.) == 0.f);
    BOOST_TEST(reachPulse::getPhase(params, 1.) == 0.25f);
    // A loop later the same phase, the next pulse
    BOOST_TEST(reachPulse::getPhase(params, 9.) == reachPulse::getPhase(params, 5.));
    BOOST_TEST(reachPulse::getPhase(params, 3999.) < 1.f);
}

BOOST_AUTO_TEST_CASE(ThePhaseOfAPulseStaysBelowAWholeStepOfItsStrength)
{
    for(const float phase : {0.f, 0.5f, 1.f})
    {
        const float packed = reachPulse::packStrengthAndPhase(1.f, phase);
        BOOST_TEST(std::floor(packed) == reachPulse::STRENGTH_STEPS);
        BOOST_TEST(packed - reachPulse::STRENGTH_STEPS < 1.f);
    }
    BOOST_TEST(reachPulse::packStrengthAndPhase(2.f, 0.f) == 2.f * reachPulse::STRENGTH_STEPS);
}

BOOST_AUTO_TEST_CASE(OnTheMapTableASoldierWalkingHasAFainterLightThanOnThePlan)
{
    militaryPlan::Params plan{1.f, 0.2f, 1.f};
    militaryPlan::Params table = plan;
    table.hasRuneCircle = true;
    const farView::Spot onPlan = militaryPlan::getSoldierSpot(plan, 10.f, 20.f);
    const farView::Spot onTable = militaryPlan::getSoldierSpot(table, 10.f, 20.f);
    // The same place and size, a fainter light of another colour than the white of the plan
    BOOST_TEST(onTable.x == onPlan.x);
    BOOST_TEST(onTable.y == onPlan.y);
    BOOST_TEST(onTable.radius == onPlan.radius);
    BOOST_TEST(onTable.strength < onPlan.strength);
    BOOST_TEST(onTable.color != onPlan.color);
}

BOOST_AUTO_TEST_CASE(AnEnemyIsHighlightedOnlyWhereTheViewerSeesItNow)
{
    mapTable::Params params{true, 1.f, 5.f, 2.5f};
    params.enemies = 0.8f;
    BOOST_TEST(mapTable::highlightsEnemy(params, true, Visibility::Visible));
    // In the fog of war the map shows what the viewer saw last, the highlight nothing
    BOOST_TEST(!mapTable::highlightsEnemy(params, true, Visibility::FogOfWar));
    BOOST_TEST(!mapTable::highlightsEnemy(params, true, Visibility::Invisible));
    // Allies and the own buildings not as enemies
    BOOST_TEST(!mapTable::highlightsEnemy(params, false, Visibility::Visible));
    // Not on the map table or with the highlight of enemies at 0: none
    mapTable::Params off = params;
    off.enemies = 0.f;
    BOOST_TEST(!mapTable::highlightsEnemy(off, true, Visibility::Visible));
    off = params;
    off.isShown = false;
    BOOST_TEST(!mapTable::highlightsEnemy(off, true, Visibility::Visible));
}

BOOST_AUTO_TEST_CASE(WithTheMarkOfEnemiesAnEnemyBearsTheMarkBesidesTheHighlight)
{
    mapTable::Params params{true, 1.f, 5.f, 2.5f};
    params.enemies = 0.8f;
    params.hasEnemyMark = true;
    BOOST_TEST(mapTable::marksEnemy(params, true, Visibility::Visible));
    BOOST_TEST(mapTable::highlightsEnemy(params, true, Visibility::Visible));
    // Seen now only, of enemies only, not with the opacity at 0: neither the mark nor the highlight
    BOOST_TEST(!mapTable::marksEnemy(params, true, Visibility::FogOfWar));
    BOOST_TEST(!mapTable::highlightsEnemy(params, true, Visibility::FogOfWar));
    BOOST_TEST(!mapTable::marksEnemy(params, true, Visibility::Invisible));
    BOOST_TEST(!mapTable::highlightsEnemy(params, false, Visibility::Visible));
    BOOST_TEST(!mapTable::marksEnemy(params, false, Visibility::Visible));
    mapTable::Params off = params;
    off.enemies = 0.f;
    BOOST_TEST(!mapTable::marksEnemy(off, true, Visibility::Visible));
    BOOST_TEST(!mapTable::highlightsEnemy(off, true, Visibility::Visible));
    // Without the switch the highlight, no mark
    off = params;
    off.hasEnemyMark = false;
    BOOST_TEST(!mapTable::marksEnemy(off, true, Visibility::Visible));
    BOOST_TEST(mapTable::highlightsEnemy(off, true, Visibility::Visible));
    // The mark lies where it is put, in the colour of the owner and the opacity set, the same size everywhere
    const farView::Spot mark = mapTable::getEnemyMark(params, 10.f, 20.f, 0xFF102030);
    BOOST_TEST((mark.kind == farView::SpotKind::EnemyMark));
    BOOST_TEST(mark.x == 10.f);
    BOOST_TEST(mark.y == 20.f);
    BOOST_TEST(mark.color == 0xFF102030u);
    BOOST_TEST(mark.strength == params.enemies);
    BOOST_TEST(mark.radius == mapTable::getEnemyMark(params, 500.f, 900.f, 0xFF405060).radius);
}

BOOST_AUTO_TEST_CASE(WithoutSettingsTheMapTableMarksTheEnemiesItHighlights)
{
    const mapTable::Params params = mapTable::getParams();
    BOOST_TEST(params.hasEnemyMark);
    BOOST_TEST(params.enemies > 0.f);
    BOOST_TEST(mapTable::marksEnemy(params, true, Visibility::Visible) == params.isShown);
}

BOOST_AUTO_TEST_CASE(TheLinesOfTheGridAreAsWideAtEveryZoomAndGrowWithTheInterface)
{
    mapTable::Params params{true, 1.f, 5.f, 2.5f};
    params.grid = 0.2f;
    params.gridWidth = 0.7f;
    // The width is in pixels of the interface: at 100 % as set, at 210 % that much wider, nothing of the zoom
    BOOST_TEST(mapTable::getGridLinePx(params, 1.f) == 0.7f, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(mapTable::getGridLinePx(params, 2.1f) == 1.47f, boost::test_tools::tolerance(1e-5f));
    // The shader gets the width and the scale of the interface with the opacity and the cell
    const glslTest::Interface fs =
      glslTest::parse(graphicsMod::glsl::Source("maplook/MapLook.colour.frag.glsl").text());
    BOOST_TEST(fs.uniforms.at("fvGrid").type == "vec4");
    BOOST_TEST(fs.functions.count("fvGridLine") == 1u);
}

BOOST_AUTO_TEST_CASE(TheGridFollowsTheNodesOfTheGround)
{
    const glslTest::Interface fs =
      glslTest::parse(graphicsMod::glsl::Source("maplook/MapLook.colour.frag.glsl").text());
    BOOST_TEST(fs.uniforms.at("fvGround").type == "sampler2D");
    BOOST_TEST(fs.uniforms.at("fvGroundArea").type == "vec4");
    // The ground of the shader lies as the world view draws its nodes
    BOOST_TEST(fs.constants.at("FV_NODE_PX") == static_cast<double>(TR_W));
    BOOST_TEST(fs.constants.at("FV_ROW_PX") == static_cast<double>(TR_H));
    BOOST_TEST(fs.constants.at("FV_HEIGHT_PX") == static_cast<double>(HEIGHT_FACTOR));
}

BOOST_AUTO_TEST_CASE(TheZonesNeedTheGroundOnlyOnTheMapTableWithAShareOfThem)
{
    namespace militaryZones = graphicsMod::farView::militaryZones;
    mapTable::Params params{true, 1.f, 5.f, 2.5f};
    // Neither grid nor zones: no ground
    BOOST_TEST(!mapTable::showsZones(params));
    BOOST_TEST(!mapTable::needsGround(params));
    // The zones of the own land or the land of enemies lie on the ground as the grid does
    params.zones = 0.3f;
    BOOST_TEST(mapTable::showsZones(params));
    BOOST_TEST(mapTable::needsGround(params));
    params.zones = 0.f;
    params.enemyLand = 0.3f;
    BOOST_TEST(mapTable::showsZones(params));
    BOOST_TEST(mapTable::needsGround(params));
    // Without the map table nothing
    params.isShown = false;
    BOOST_TEST(!mapTable::showsZones(params));
    BOOST_TEST(!mapTable::needsGround(params));
    // The shader reads the codes of the zones as the code writes them, and has a colour for every player
    const glslTest::Interface fs =
      glslTest::parse(graphicsMod::glsl::Source("maplook/MapLook.colour.frag.glsl").text());
    BOOST_TEST(fs.uniforms.at("fvZones").type == "vec2");
    BOOST_TEST(fs.uniforms.at("fvLandColours").type == "vec3");
    BOOST_TEST(fs.uniforms.at("fvLandColours").count == MAX_PLAYERS);
    using militaryZones::Zone;
    BOOST_TEST(fs.constants.at("FV_ZONE_INLAND") == militaryZones::getCode(Zone::Inland));
    BOOST_TEST(fs.constants.at("FV_ZONE_MIDDLE") == militaryZones::getCode(Zone::Middle));
    BOOST_TEST(fs.constants.at("FV_ZONE_BORDER") == militaryZones::getCode(Zone::Border));
    BOOST_TEST(fs.constants.at("FV_ZONE_ENEMY") == militaryZones::ENEMY_CODE);
    for(const char* function : {"fvLandShares", "fvLandZones", "fvGroundSquare"})
        BOOST_TEST(fs.functions.count(function) == 1u, function);
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_CASE(TheRegisterSetsThePatternOfTheZonesInItsUnits)
{
    namespace reg = graphicsMod::reg;
    const auto defaultOf = [](const reg::Key key) { return static_cast<float>(reg::entry(key).defaultValue); };
    mapTable::Params params{true, 1.f, 5.f, 2.5f};
    params.zoneLine = defaultOf(reg::Key::far_view_military_zones_line_percent) / 100.f;
    params.zoneSpacing = defaultOf(reg::Key::far_view_military_zones_spacing_px);
    params.landDot = defaultOf(reg::Key::far_view_military_enemy_land_dot_percent) / 100.f;
    params.landSpacing = defaultOf(reg::Key::far_view_military_enemy_land_spacing_px);
    // Spacings in pixels of the map, widths in pixels of the interface: lines of a third of a pixel 10 apart, dots of
    // nearly a pixel 10 apart
    const std::array<float, 4> pattern = mapTable::getZonePattern(params);
    BOOST_TEST(pattern == (std::array<float, 4>{10.f, 0.34f, 10.f, 0.91f}), boost::test_tools::per_element());
    // Without settings lines of a pixel 20 apart, dots of two 20 apart
    BOOST_TEST(mapTable::getZonePattern(mapTable::Params{}) == (std::array<float, 4>{20.f, 1.f, 20.f, 2.f}),
               boost::test_tools::per_element());
    // A spacing below a pixel is a pixel, the shader divides by it
    params.zoneSpacing = 0.f;
    params.landSpacing = 0.5f;
    BOOST_TEST(mapTable::getZonePattern(params)[0] == 1.f);
    BOOST_TEST(mapTable::getZonePattern(params)[2] == 1.f);
    const glslTest::Interface fs =
      glslTest::parse(graphicsMod::glsl::Source("maplook/MapLook.colour.frag.glsl").text());
    BOOST_TEST(fs.uniforms.at("fvZonePattern").type == "vec4");
}
