// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewMilitary.h"
#include "graphicsMod/farview/FarViewOverlay.h"
#include <boost/test/unit_test.hpp>
#include <cmath>

namespace farView = graphicsMod::farView;
namespace overlay = graphicsMod::farView::overlay;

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

BOOST_AUTO_TEST_SUITE_END()
