// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/Register.h"
#include "graphicsMod/wind/ForestWind.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <array>
#include <cmath>

namespace fw = graphicsMod::forestWind;
namespace reg = graphicsMod::reg;

namespace {
/// All switches of the wind at their defaults before and after each test
struct Defaults
{
    Defaults() { reset(); }
    ~Defaults() { reset(); }
    static void reset()
    {
        for(const reg::Key key : {reg::Key::wind_forest, reg::Key::wind_forest_tilt_deg,
                                  reg::Key::wind_forest_speed_nodes_s, reg::Key::wind_forest_width_nodes,
                                  reg::Key::wind_forest_recoil_percent, reg::Key::wind_forest_brighten_percent})
            reg::set(key, reg::entry(key).defaultValue);
    }
};

/// A sprite of 40 x 80 with its foot at y = 100 (screen y down), texture 0..1
struct Quad
{
    std::array<GLfloat, 8> v = {{50, 20, 50, 100, 90, 100, 90, 20}};
    std::array<GLfloat, 8> t = {{0, 0, 0, 1, 1, 1, 1, 0}};
    graphicsMod::frame::SpriteArrays arrays()
    {
        graphicsMod::frame::SpriteArrays a;
        a.vertices = v.data();
        a.texCoords = t.data();
        return a;
    }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(ForestWindSuite, Defaults)

BOOST_AUTO_TEST_CASE(OffByDefault)
{
    // Default 0: no tree leans, the picture is as before
    BOOST_TEST(reg::entry(reg::Key::wind_forest).defaultValue == 0);
    BOOST_TEST(!fw::isOn());
    reg::set(reg::Key::wind_forest, 1);
    BOOST_TEST(fw::isOn());
    // Outside a scope of a tree, nothing leans
    BOOST_TEST(!fw::currentSway().has_value());
    {
        const fw::TreeScope scope(3, 4, 64, 64);
        BOOST_TEST(fw::currentSway().has_value());
    }
    BOOST_TEST(!fw::currentSway().has_value());
}

BOOST_AUTO_TEST_CASE(ValuesInTheirUnits)
{
    // Defaults: lean 9 degrees, gusts 4 nodes per second, 9 nodes wide, swing back 30 %, brightening 50 %
    const fw::Params p = fw::getParams();
    BOOST_TEST(p.tiltDeg == 9.f);
    BOOST_TEST(p.speedNodesPerSec == 4.f);
    BOOST_TEST(p.widthNodes == 9.f);
    BOOST_TEST(p.recoil == 0.3f);
    BOOST_TEST(p.brighten == 0.5f);
    reg::set(reg::Key::wind_forest_tilt_deg, 12);
    BOOST_TEST(fw::getParams().tiltDeg == 12.f);
}

BOOST_AUTO_TEST_CASE(FieldRepeatsWithTheMapAndTravels)
{
    const fw::Params params = fw::getParams();
    const PointF size = fw::getGroundSize(128, 128);
    float maxGust = 0.f, minGust = 1.f;
    for(int i = 0; i < 40; i++)
    {
        const PointF p = fw::getGroundPos(i * 3, i * 5 % 128);
        const double t = i * 0.37;
        const fw::Sway a = fw::getSway(p, size, t, params);
        // Without a seam where the map wraps
        const fw::Sway b = fw::getSway(PointF(p.x + size.x, p.y + size.y), size, t, params);
        BOOST_TEST(std::abs(a.gust - b.gust) < 1e-3f);
        BOOST_TEST(a.gust >= 0.f);
        BOOST_TEST(a.gust <= 1.f);
        BOOST_TEST(a.lean <= 1.f);
        BOOST_TEST(a.lean >= -params.recoil - 1e-4f);
        maxGust = std::max(maxGust, a.gust);
        minGust = std::min(minGust, a.gust);
    }
    // Gusts and calm both occur
    BOOST_TEST(maxGust > 0.6f);
    BOOST_TEST(minGust < 0.05f);
    // One place sees gust and calm over time (a wave passes), not the same at all times
    float lo = 1.f, hi = 0.f;
    for(int i = 0; i < 400; i++)
    {
        const fw::Sway s = fw::getSway(fw::getGroundPos(10, 10), size, i * 0.25, params);
        lo = std::min(lo, s.gust);
        hi = std::max(hi, s.gust);
    }
    BOOST_TEST(hi - lo > 0.5f);
}

BOOST_AUTO_TEST_CASE(TrunkStaysAndCrownLeansWithTheWind)
{
    Quad quad;
    fw::Strips strips;
    fw::Params params;
    fw::Sway sway;
    sway.gust = 1.f;
    sway.lean = 1.f;
    BOOST_REQUIRE(fw::makeStrips(quad.arrays(), sway, params, -1.f, strips));
    BOOST_TEST(strips.numVertices == 4u * fw::NUM_STRIPS);
    BOOST_TEST(strips.vertices.size() == strips.numVertices * 2u);
    BOOST_TEST(strips.texCoords.size() == strips.numVertices * 2u);
    BOOST_TEST(strips.colors.size() == strips.numVertices * 4u);
    BOOST_TEST(strips.lightColors.size() == strips.numVertices * 4u);
    float lowestX = 0.f, topX = 0.f, topY = 1e9f, footY = -1e9f;
    for(unsigned i = 0; i < strips.numVertices; i++)
    {
        const float x = strips.vertices[i * 2], y = strips.vertices[i * 2 + 1];
        // The left edge of the sprite stays at 50 at the foot and moves left at the top (square of the height)
        if(x < 70.f && y >= footY)
        {
            footY = y;
            lowestX = x;
        }
        if(x < 70.f && y <= topY)
        {
            topY = y;
            topX = x;
        }
    }
    BOOST_TEST(footY == 100.f);
    BOOST_TEST(lowestX == 50.f);
    BOOST_TEST(topY == 20.f);
    // 80 px high: 80 * tan(lean) px to the left
    BOOST_TEST(topX == 50.f - 80.f * std::tan(params.tiltDeg * 3.14159265f / 180.f),
               boost::test_tools::tolerance(1e-3));
    // The tint of the light grows with the height: none at the foot, the brightening at the top
    for(unsigned i = 0; i < strips.numVertices; i++)
    {
        const float y = strips.vertices[i * 2 + 1];
        const auto alpha = static_cast<float>(strips.lightColors[i * 4 + 3]);
        BOOST_TEST(alpha == std::lround(255.f * params.brighten * (100.f - y) / 80.f),
                   boost::test_tools::tolerance(0.01));
    }
    // Same texture area: the strips cover 0..1
    BOOST_TEST(*std::min_element(strips.texCoords.begin(), strips.texCoords.end()) == 0.f);
    BOOST_TEST(*std::max_element(strips.texCoords.begin(), strips.texCoords.end()) == 1.f);
}

BOOST_AUTO_TEST_CASE(NoGustNoLightAndSlantedQuadsStay)
{
    Quad quad;
    fw::Strips strips;
    const fw::Params params;
    fw::Sway calm;
    BOOST_REQUIRE(fw::makeStrips(quad.arrays(), calm, params, -1.f, strips));
    BOOST_TEST(strips.lightColors.empty());
    for(unsigned i = 0; i < strips.numVertices; i++)
        BOOST_TEST(strips.vertices[i * 2] >= 49.99f);
    // A quad that is no upright rectangle is left alone
    quad.v = {{50, 20, 60, 100, 90, 100, 90, 20}};
    fw::Sway gust;
    gust.gust = gust.lean = 1.f;
    BOOST_TEST(!fw::makeStrips(quad.arrays(), gust, params, -1.f, strips));
    // Without a tree no sprite is cut
    quad.v = {{50, 20, 50, 100, 90, 100, 90, 20}};
    BOOST_TEST(!fw::shear(quad.arrays(), 4, strips));
}

BOOST_AUTO_TEST_SUITE_END()
