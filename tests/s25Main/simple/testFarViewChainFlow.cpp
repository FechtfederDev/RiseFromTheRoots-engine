// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewChainFlow.h"
#include <boost/test/unit_test.hpp>
#include <cmath>
#include <vector>

namespace flow = graphicsMod::farView::chainFlow;

namespace {
constexpr float LENGTH = 300.f;
constexpr float SPEED = 30.f;
constexpr float SPACING = 90.f;
} // namespace

BOOST_AUTO_TEST_SUITE(FarViewChainFlowSuite)

BOOST_AUTO_TEST_CASE(TheLightsGlideAlongTheWayOneSpacingApart)
{
    const std::vector<float> now = flow::getLightPositions(LENGTH, SPEED, SPACING, 0.f, 100.25);
    BOOST_TEST_REQUIRE(now.size() >= 3u);
    for(size_t i = 1; i < now.size(); i++)
        BOOST_TEST(now[i] - now[i - 1] == SPACING, boost::test_tools::tolerance(1e-3f));
    for(const float at : now)
        BOOST_TEST((at >= 0.f && at < LENGTH));
    // Half a second later each light is half a second of the speed further on
    const std::vector<float> later = flow::getLightPositions(LENGTH, SPEED, SPACING, 0.f, 100.75);
    BOOST_TEST(later.front() - now.front() == SPEED / 2.f, boost::test_tools::tolerance(1e-3f));
}

BOOST_AUTO_TEST_CASE(AtItsPhaseALightStartsAtTheBeginningOfTheWay)
{
    BOOST_TEST(flow::getLightPositions(LENGTH, SPEED, SPACING, 1.5f, 1.5).front() == 0.f);
    BOOST_TEST(flow::getLightPositions(LENGTH, SPEED, SPACING, 1.5f, 1.5 + SPACING / SPEED).front() == 0.f,
               boost::test_tools::tolerance(1e-3f));
}

BOOST_AUTO_TEST_CASE(WithoutSpeedOrWayThereAreNoLights)
{
    BOOST_TEST(flow::getLightPositions(LENGTH, 0.f, SPACING, 0.f, 3.).empty());
    BOOST_TEST(flow::getLightPositions(0.f, SPEED, SPACING, 0.f, 3.).empty());
}

BOOST_AUTO_TEST_CASE(ALightFadesInAndOutAtTheEndsOfTheWay)
{
    constexpr float fade = 24.f;
    BOOST_TEST(flow::getFade(0.f, LENGTH, fade) == 0.f);
    BOOST_TEST(flow::getFade(LENGTH, LENGTH, fade) == 0.f);
    BOOST_TEST(flow::getFade(LENGTH / 2.f, LENGTH, fade) == 1.f);
    BOOST_TEST(flow::getFade(fade / 2.f, LENGTH, fade) > 0.f);
    BOOST_TEST(flow::getFade(fade / 2.f, LENGTH, fade) < 1.f);
}

BOOST_AUTO_TEST_CASE(SuppliesAreWarmAndDeliveriesCold)
{
    const graphicsMod::uiTokens::Rgba supply = flow::getColor(true);
    const graphicsMod::uiTokens::Rgba delivery = flow::getColor(false);
    BOOST_TEST(supply.r > supply.b);
    BOOST_TEST(delivery.b > delivery.r);
}

BOOST_AUTO_TEST_SUITE_END()
