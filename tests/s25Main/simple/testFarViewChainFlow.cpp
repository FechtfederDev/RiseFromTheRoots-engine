// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewBlueprint.h"
#include "graphicsMod/farview/FarViewChainFlow.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace blueprint = graphicsMod::farView::blueprint;
namespace flow = graphicsMod::farView::chainFlow;

namespace {
constexpr float LENGTH = 300.f;
/// The flow as set: 30 pixels of the interface per second, a light every 3 seconds
constexpr flow::Params PARAMS{1.f, 3.f, 30.f};
constexpr float SPACING = 90.f;
/// A long way over the map, on which a wrong spacing moves the last lights the most
constexpr float LONG_WAY = 3000.f;

/// The positions of the lights that are seen at all
std::vector<float> getPositions(const std::vector<flow::Light>& lights)
{
    std::vector<float> positions;
    for(const flow::Light& light : lights)
        positions.push_back(light.position);
    return positions;
}

/// The opacity of the light at the position, 0 without one there
float getOpacityAt(const std::vector<flow::Light>& lights, const float position)
{
    constexpr float tolerance = 0.05f;
    for(const flow::Light& light : lights)
    {
        if(std::abs(light.position - position) < tolerance)
            return light.opacity;
    }
    return 0.f;
}

/// The largest change of the opacity at a place of the way, of all lights of both frames but those at its ends
float getLargestChange(const std::vector<flow::Light>& before, const std::vector<flow::Light>& after)
{
    constexpr float END = 4.f;
    float change = 0.f;
    for(const auto& [from, to] : {std::pair(&before, &after), std::pair(&after, &before)})
    {
        for(const flow::Light& light : *from)
        {
            if(light.position > END && light.position < LONG_WAY - END)
                change = std::max(change, std::abs(light.opacity - getOpacityAt(*to, light.position)));
        }
    }
    return change;
}
} // namespace

BOOST_AUTO_TEST_SUITE(FarViewChainFlowSuite)

BOOST_AUTO_TEST_CASE(TheLightsGlideAlongTheWayOneSpacingApart)
{
    flow::Glide glide;
    glide.advance(PARAMS, 1.f, 100.25);
    const std::vector<float> now = getPositions(glide.getLights(LENGTH, true));
    BOOST_TEST_REQUIRE(now.size() >= 3u);
    for(size_t i = 1; i < now.size(); i++)
        BOOST_TEST(now[i] - now[i - 1] == SPACING, boost::test_tools::tolerance(1e-3f));
    for(const float at : now)
        BOOST_TEST((at >= 0.f && at < LENGTH));
    // Half a second later each light is half a second of the speed further on
    glide.advance(PARAMS, 1.f, 100.75);
    const std::vector<float> later = getPositions(glide.getLights(LENGTH, true));
    BOOST_TEST(later.front() - now.front() == PARAMS.speedPx / 2.f, boost::test_tools::tolerance(1e-3f));
}

BOOST_AUTO_TEST_CASE(TheSameTimeShowsTheSameLightsHoweverTheViewGotThere)
{
    flow::Glide opened, watched;
    for(unsigned i = 0; i < 12; i++)
        watched.advance(PARAMS, 1.f, 10. + (0.25 * i));
    opened.advance(PARAMS, 1.f, 13.);
    watched.advance(PARAMS, 1.f, 13.);
    const std::vector<float> positions = getPositions(opened.getLights(LENGTH, true));
    BOOST_TEST(getPositions(watched.getLights(LENGTH, true)) == positions, boost::test_tools::per_element());
    // Closed for a while at another zoom
    watched.advance(PARAMS, 4.f, 13.5);
    watched.advance(PARAMS, 1.f, 60.);
    opened.advance(PARAMS, 1.f, 60.);
    BOOST_TEST(getPositions(watched.getLights(LENGTH, true)) == getPositions(opened.getLights(LENGTH, true)),
               boost::test_tools::per_element());
}

BOOST_AUTO_TEST_CASE(ZoomingMovesNoLightAlongTheWay)
{
    // In and out over more than the whole zoom, in small steps within one moment
    constexpr unsigned NUM_STEPS = 400;
    flow::Glide glide;
    glide.advance(PARAMS, 1.f, 1000.);
    for(const bool isSupply : {true, false})
    {
        const std::vector<flow::Light> before = glide.getLights(LONG_WAY, isSupply);
        BOOST_TEST_REQUIRE(before.size() > 30u);
        for(unsigned i = 0; i <= NUM_STEPS; i++)
        {
            glide.advance(PARAMS, std::pow(2.f, 3.f * std::sin(static_cast<float>(i) / 40.f)), 1000.);
            BOOST_TEST(getLargestChange(before, glide.getLights(LONG_WAY, isSupply)) == 0.f);
        }
    }
}

BOOST_AUTO_TEST_CASE(WhileTheZoomChangesEachLightKeepsItsPaceAndFadesWithoutAJump)
{
    constexpr double FRAME_S = 1. / 60.;
    constexpr unsigned NUM_FRAMES = 600;
    flow::Glide glide;
    double seconds = 1000.;
    float perPixel = 1.f;
    glide.advance(PARAMS, perPixel, seconds);
    std::vector<flow::Light> before = glide.getLights(LONG_WAY, true);
    size_t fewest = before.size(), most = before.size();
    for(unsigned i = 1; i <= NUM_FRAMES; i++)
    {
        seconds += FRAME_S;
        perPixel = std::pow(2.f, 2.f * std::sin(static_cast<float>(i) / 60.f));
        glide.advance(PARAMS, perPixel, seconds);
        const std::vector<flow::Light> after = glide.getLights(LONG_WAY, true);
        // Back by the pace of this zoom each light is where it was
        std::vector<flow::Light> moved = after;
        for(flow::Light& light : moved)
            light.position -= PARAMS.speedPx * perPixel * static_cast<float>(FRAME_S);
        BOOST_TEST(getLargestChange(before, moved) < 0.06f);
        fewest = std::min(fewest, after.size());
        most = std::max(most, after.size());
        before = after;
    }
    // The spacing followed the zoom all the same
    BOOST_TEST(fewest * 3u < most);
}

BOOST_AUTO_TEST_CASE(AtRestTheSpacingIsNearTheOneSetAndAllLightsAreFull)
{
    for(const float perPixel : {0.25f, 0.4f, 0.7f, 1.f, 1.4f, 2.f, 3.f, 5.f})
    {
        BOOST_TEST_CONTEXT("pixels of the world per pixel " << perPixel)
        {
            flow::Glide glide;
            glide.advance(PARAMS, 1.f, 1000.);
            for(unsigned i = 0; i < 30; i++)
                glide.advance(PARAMS, perPixel, 1000. + (0.1 * i));
            for(const bool isSupply : {true, false})
            {
                const std::vector<flow::Light> lights = glide.getLights(LONG_WAY, isSupply);
                BOOST_TEST_REQUIRE(lights.size() > 2u);
                for(const flow::Light& light : lights)
                    BOOST_TEST(light.opacity == 1.f);
                const float share = (lights[1].position - lights[0].position) / (SPACING * perPixel);
                BOOST_TEST(share > 0.65f);
                BOOST_TEST(share < 1.55f);
            }
            // The deliveries lie well between the supplies
            const float spacing =
              glide.getLights(LONG_WAY, true)[1].position - glide.getLights(LONG_WAY, true)[0].position;
            const float offset =
              std::abs(glide.getLights(LONG_WAY, false)[0].position - glide.getLights(LONG_WAY, true)[0].position);
            BOOST_TEST(offset > 0.3f * spacing);
            BOOST_TEST(offset < 0.7f * spacing);
        }
    }
}

BOOST_AUTO_TEST_CASE(OtherSettingsSetTheSpacingAtOnce)
{
    flow::Glide glide;
    glide.advance(PARAMS, 1.f, 1000.);
    glide.advance(flow::Params{1.f, 4.f, 30.f}, 1.f, 1000.1);
    const std::vector<float> positions = getPositions(glide.getLights(LENGTH, true));
    BOOST_TEST_REQUIRE(positions.size() >= 2u);
    BOOST_TEST(positions[1] - positions[0] == 120.f, boost::test_tools::tolerance(1e-3f));
}

BOOST_AUTO_TEST_CASE(WithoutSpeedOrWayThereAreNoLights)
{
    flow::Glide glide;
    BOOST_TEST(glide.getLights(LENGTH, true).empty());
    glide.advance(flow::Params{1.f, 3.f, 0.f}, 1.f, 3.);
    BOOST_TEST(glide.getLights(LENGTH, true).empty());
    glide.advance(PARAMS, 1.f, 3.);
    BOOST_TEST(glide.getLights(0.f, true).empty());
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
