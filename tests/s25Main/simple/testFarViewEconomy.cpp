// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewEconomy.h"
#include <boost/test/unit_test.hpp>

namespace farView = graphicsMod::farView;

BOOST_AUTO_TEST_SUITE(FarViewEconomySuite)

BOOST_AUTO_TEST_CASE(ProductivityRunsFromRedToGreen)
{
    BOOST_TEST(farView::getProductivityColor(0) == farView::PRODUCTIVITY_BAD_COLOR);
    BOOST_TEST(farView::getProductivityColor(100) == farView::PRODUCTIVITY_GOOD_COLOR);
    // More than the full productivity counts as full
    BOOST_TEST(farView::getProductivityColor(250) == farView::PRODUCTIVITY_GOOD_COLOR);
    // Red falls and green rises from bad to good
    const unsigned half = farView::getProductivityColor(50);
    BOOST_TEST(((half >> 16) & 0xFF) < ((farView::PRODUCTIVITY_BAD_COLOR >> 16) & 0xFF));
    BOOST_TEST(((half >> 8) & 0xFF) > ((farView::PRODUCTIVITY_BAD_COLOR >> 8) & 0xFF));
    BOOST_TEST((half >> 24) == 0xFFu);
}

BOOST_AUTO_TEST_CASE(SpotUnderProductionBuildingsOnly)
{
    const farView::EconomyRenderer renderer(3.f, 0.7f);
    farView::BuildingFacts farm;
    farm.kind = farView::BuildingFacts::Kind::Production;
    farm.productivity = 80;
    const auto spots = renderer.getSpots(farm);
    BOOST_REQUIRE_EQUAL(spots.size(), 1u);
    BOOST_TEST(spots[0].radius == 3.f * farView::NODE_WIDTH);
    BOOST_TEST(spots[0].strength == 0.7f);
    BOOST_TEST(spots[0].color == farView::getProductivityColor(80));
    farView::BuildingFacts barracks;
    barracks.kind = farView::BuildingFacts::Kind::Military;
    BOOST_TEST(renderer.getSpots(barracks).empty());
}

BOOST_AUTO_TEST_SUITE_END()
