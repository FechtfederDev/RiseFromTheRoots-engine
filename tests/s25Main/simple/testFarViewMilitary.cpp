// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewMilitary.h"
#include <boost/test/unit_test.hpp>

namespace farView = graphicsMod::farView;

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

BOOST_AUTO_TEST_SUITE_END()
