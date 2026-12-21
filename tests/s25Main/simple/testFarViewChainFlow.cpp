// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewBlueprint.h"
#include "graphicsMod/farview/FarViewChainFlow.h"
#include <boost/test/unit_test.hpp>
#include <cmath>
#include <vector>

namespace blueprint = graphicsMod::farView::blueprint;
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

BOOST_AUTO_TEST_CASE(ALightIsNowhereBrighterThanItsRoadAndGoneOnAnUnlitOne)
{
    const std::vector<float> lights{1.f, 0.4f, 0.f, 0.8f};
    const std::vector<float> opacities = flow::getNodeOpacities(lights);
    BOOST_TEST_REQUIRE(opacities.size() == lights.size() + 1u);
    for(size_t i = 0; i < lights.size(); i++)
    {
        BOOST_TEST(opacities[i] <= lights[i]);
        BOOST_TEST(opacities[i + 1u] <= lights[i]);
    }
    BOOST_TEST(opacities.front() == 1.f);
    BOOST_TEST(opacities.back() == 0.8f);
    BOOST_TEST(flow::getNodeOpacities({}).empty());
}

BOOST_AUTO_TEST_CASE(EachPieceOfRoadHasItsLightsOnceEachWay)
{
    const auto at = [](const MapCoord x) { return MapPoint(x, 0); };
    const std::vector<MapPoint> trunk{at(1), at(2), at(3), at(4)};
    const std::vector<MapPoint> joining{MapPoint(2, 1), at(2), at(3)};
    // The longer way keeps its pieces, the other one ends where it joins it
    const auto joined = blueprint::withoutShared({{joining, true, 1.f}, {trunk, true, 1.f}});
    BOOST_TEST_REQUIRE(joined.size() == 2u);
    BOOST_TEST((joined[0].nodes == trunk));
    BOOST_TEST((joined[1].nodes == std::vector<MapPoint>{MapPoint(2, 1), at(2)}));
    // The way back and the way to the other side of the middle are ways of their own
    const std::vector<MapPoint> back(trunk.rbegin(), trunk.rend());
    BOOST_TEST(blueprint::withoutShared({{trunk, true, 1.f}, {back, true, 1.f}, {trunk, false, 1.f}}).size() == 3u);
    // The way with more of the gold counts first
    const auto shares = blueprint::withoutShared({{trunk, true, 0.5f}, {{at(2), at(3)}, true, 1.f}});
    BOOST_TEST_REQUIRE(shares.size() == 3u);
    BOOST_TEST(shares[0].share == 1.f);
    BOOST_TEST((shares[1].nodes == std::vector<MapPoint>{at(1), at(2)}));
    BOOST_TEST((shares[2].nodes == std::vector<MapPoint>{at(3), at(4)}));
}

BOOST_AUTO_TEST_CASE(SuppliesAreWarmAndDeliveriesCold)
{
    const graphicsMod::uiTokens::Rgba supply = flow::getColor(true);
    const graphicsMod::uiTokens::Rgba delivery = flow::getColor(false);
    BOOST_TEST(supply.r > supply.b);
    BOOST_TEST(delivery.b > delivery.r);
}

BOOST_AUTO_TEST_SUITE_END()
