// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewMilitary.h"
#include "graphicsMod/farview/FarViewMilitaryPlan.h"
#include "graphicsMod/farview/FarViewOverlay.h"
#include <boost/test/unit_test.hpp>
#include <cmath>
#include <utility>

namespace farView = graphicsMod::farView;
namespace overlay = graphicsMod::farView::overlay;
namespace militaryPlan = graphicsMod::farView::militaryPlan;

namespace {
float getBrightness(const std::array<float, 3>& c)
{
    return (0.2126f * c[0]) + (0.7152f * c[1]) + (0.0722f * c[2]);
}

farView::BuildingFacts makeFortress(unsigned reach, unsigned soldiers)
{
    farView::BuildingFacts facts;
    facts.kind = farView::BuildingFacts::Kind::Military;
    facts.soldiersByRank = {soldiers, 0, 0, 0, 0};
    facts.reachNodes = reach;
    return facts;
}
} // namespace

BOOST_AUTO_TEST_SUITE(FarViewOverlaySuite)

BOOST_AUTO_TEST_CASE(GlowRisesInBrightnessWithThePower)
{
    // Readable without telling hues apart: the brightness never falls as the power rises
    float last = -1.f;
    for(unsigned i = 0; i <= 100; i++)
    {
        const float brightness = getBrightness(overlay::getGlowColour(static_cast<float>(i) / 100.f));
        BOOST_TEST(brightness >= last);
        last = brightness;
    }
    // No green: the red always leads
    for(unsigned i = 0; i <= 10; i++)
    {
        const auto colour = overlay::getGlowColour(static_cast<float>(i) / 10.f);
        BOOST_TEST(colour[0] >= colour[1]);
        BOOST_TEST(colour[1] >= colour[2]);
    }
}

BOOST_AUTO_TEST_CASE(NumberOfLinesGrowsWithThePower)
{
    BOOST_TEST(overlay::getNumLines(0.f) == 1u);
    BOOST_TEST(overlay::getNumLines(1.f) == overlay::MAX_LINES);
    unsigned last = 0;
    for(unsigned i = 0; i <= 100; i++)
    {
        const unsigned lines = overlay::getNumLines(static_cast<float>(i) / 100.f);
        BOOST_TEST(lines >= last);
        last = lines;
    }
}

BOOST_AUTO_TEST_CASE(ReachDistanceInNodes)
{
    BOOST_TEST(overlay::getReachDistance(0.f, 0.f) == 0.f);
    // Along a row a node is 56 pixels, up the rows 28
    BOOST_TEST(overlay::getReachDistance(56.f * 5.f, 0.f) == 5.f, boost::test_tools::tolerance(0.001));
    // (the rounded corners of the hexagon: a little more than 5 straight up)
    BOOST_TEST(std::abs(overlay::getReachDistance(0.f, 28.f * 5.f) - 5.f) < 0.1f);
    BOOST_TEST(overlay::getReachDistance(-56.f, 0.f) == overlay::getReachDistance(56.f, 0.f));
}

BOOST_AUTO_TEST_CASE(SizeIsTheReachOfTheTypeNeverTheSoldiers)
{
    const farView::MilitaryRenderer renderer(6.f, 1.f, farView::MilitaryLook::Aura);
    const auto few = renderer.getSpots(makeFortress(11, 1));
    const auto many = renderer.getSpots(makeFortress(11, 12));
    BOOST_REQUIRE_EQUAL(few.size(), 2u);
    BOOST_CHECK(few[0].kind == farView::SpotKind::Aura);
    BOOST_TEST(few[0].radius == 11.f);
    BOOST_TEST(many[0].radius == few[0].radius);
    BOOST_TEST(many[0].strength > few[0].strength);
    // The mark of the coins shines over the building
    BOOST_CHECK(few[1].kind == farView::SpotKind::Mark);
}

BOOST_AUTO_TEST_CASE(OverlayHoldsAtMostItsSpots)
{
    overlay::begin();
    for(unsigned i = 0; i < overlay::MAX_SPOTS + 5; i++)
        overlay::add(farView::Spot{0.f, 0.f, 1.f, 1.f, 0u});
    BOOST_TEST(overlay::getSpots().size() == overlay::MAX_SPOTS);
    overlay::begin();
    BOOST_TEST(overlay::getSpots().empty());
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
    BOOST_TEST(renderer.getSpots(makeFortress(11, 0)).empty());
    const auto weak = renderer.getSpots(makeFortress(11, 1));
    farView::BuildingFacts generals = makeFortress(11, 0);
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

BOOST_AUTO_TEST_SUITE_END()
