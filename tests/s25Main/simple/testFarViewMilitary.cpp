// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewMilitary.h"
#include <boost/test/unit_test.hpp>

namespace farView = graphicsMod::farView;

namespace {
farView::BuildingFacts makeMilitary(const std::array<unsigned, farView::NUM_RANKS>& soldiers, bool coins)
{
    farView::BuildingFacts facts;
    facts.kind = farView::BuildingFacts::Kind::Military;
    facts.x = 100.f;
    facts.y = 200.f;
    facts.color = 0xFF3366CC;
    facts.soldiersByRank = soldiers;
    facts.coinsAccepted = coins;
    return facts;
}
} // namespace

BOOST_AUTO_TEST_SUITE(FarViewMilitarySuite)

BOOST_AUTO_TEST_CASE(HigherRanksWeighMore)
{
    // The same number of soldiers: generals are stronger than privates
    BOOST_TEST(farView::getMilitaryStrength({0, 0, 0, 0, 6}) > farView::getMilitaryStrength({6, 0, 0, 0, 0}));
    BOOST_TEST(farView::getMilitaryStrength({0, 0, 0, 0, 0}) == 0.f);
    // A fortress full of generals is the strongest there is
    BOOST_TEST(farView::getMilitaryStrength({0, 0, 0, 0, 12}) == 1.f);
    BOOST_TEST(farView::getMilitaryStrength({0, 0, 0, 0, 6}) == 1.f);
}

BOOST_AUTO_TEST_CASE(MoreSoldiersNeverWeaken)
{
    float last = 0.f;
    for(unsigned privates = 0; privates < 20; privates++)
    {
        const float strength = farView::getMilitaryStrength({privates, 0, 0, 0, 0});
        BOOST_TEST(strength >= last);
        BOOST_TEST(strength <= 1.f);
        last = strength;
    }
}

BOOST_AUTO_TEST_CASE(HeatSpotAndCoinMark)
{
    const farView::MilitaryRenderer renderer(6.f, 0.5f);
    const auto spots = renderer.getSpots(makeMilitary({0, 0, 0, 0, 6}, true));
    BOOST_REQUIRE_EQUAL(spots.size(), 2u);
    BOOST_TEST(spots[0].radius == 6.f * farView::NODE_WIDTH);
    BOOST_TEST(spots[0].strength == 0.5f);
    BOOST_TEST(spots[0].color == 0xFF3366CCu);
    BOOST_TEST(spots[1].color == farView::COIN_ON_COLOR);
    BOOST_TEST(renderer.getSpots(makeMilitary({1, 0, 0, 0, 0}, false))[1].color == farView::COIN_OFF_COLOR);
}

BOOST_AUTO_TEST_CASE(OnlyMilitaryBuildingsGetSpots)
{
    const farView::MilitaryRenderer renderer(6.f, 1.f);
    farView::BuildingFacts farm;
    farm.productivity = 100;
    BOOST_TEST(renderer.getSpots(farm).empty());
}

BOOST_AUTO_TEST_SUITE_END()
