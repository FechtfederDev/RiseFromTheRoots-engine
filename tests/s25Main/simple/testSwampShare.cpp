// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/water/SwampShare.h"
#include "gameData/MaxPlayers.h"
#include <boost/test/unit_test.hpp>

namespace swampShare = graphicsMod::swampShare;

BOOST_AUTO_TEST_SUITE(SwampShareSuite)

// The values of the players (index + 1) in the same channel stay below the shares
BOOST_AUTO_TEST_CASE(SharesAreAboveThePlayersOfTheMask)
{
    BOOST_TEST(swampShare::MASK_NONE > MAX_PLAYERS);
    BOOST_TEST(swampShare::getMaskValue(0.f) * 255.f == static_cast<float>(swampShare::MASK_NONE),
               boost::test_tools::tolerance(1e-4f));
    BOOST_TEST(swampShare::getMaskValue(1.f) == 1.f);
    BOOST_TEST(swampShare::getMaskValue(0.3f) < swampShare::getMaskValue(0.4f));
    BOOST_TEST(swampShare::getMaskValue(-1.f) == swampShare::getMaskValue(0.f));
    BOOST_TEST(swampShare::getMaskValue(2.f) == 1.f);
}

// Swamp without water near it and open water are left to the layers of the mask
BOOST_AUTO_TEST_CASE(OnlyTheWayFromSwampToWaterFades)
{
    BOOST_TEST(!swampShare::isFading(true, {{1.f, 1.f, 1.f}}));
    BOOST_TEST(!swampShare::isFading(false, {{0.f, 0.f, 0.f}}));
    BOOST_TEST(swampShare::isFading(true, {{1.f, 0.6f, 1.f}}));
    BOOST_TEST(swampShare::isFading(false, {{0.f, 0.f, 0.4f}}));
    // The share of the neighbours reaches beyond the border: a small pool in the swamp, a small swamp in a lake
    BOOST_TEST(swampShare::isFading(false, {{1.f, 1.f, 1.f}}));
    BOOST_TEST(swampShare::isFading(true, {{0.f, 0.f, 0.f}}));
}

BOOST_AUTO_TEST_SUITE_END()
