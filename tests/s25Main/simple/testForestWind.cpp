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
                                  reg::Key::wind_forest_recoil_percent, reg::Key::wind_forest_brighten_percent,
                                  reg::Key::wind_forest_gust_gap_s, reg::Key::wind_forest_trunk_percent})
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

BOOST_AUTO_TEST_CASE(OnByDefaultWithHdGraphicsOnly)
{
    const reg::Entry& entry = reg::entry(reg::Key::wind_forest);
    BOOST_TEST(entry.defaultValue == 1);
    BOOST_TEST((entry.status == reg::Status::Accepted));
    // (the gusts all the time: an image is never calm)
    reg::set(reg::Key::wind_forest_gust_gap_s, 0);
    const auto isTreeInWind = [] {
        const fw::TreeScope scope(3, 4);
        return fw::currentSway().has_value();
    };
    fw::beginImage(true, 64, 64);
    BOOST_TEST(isTreeInWind());
    // Outside of a tree nothing leans
    BOOST_TEST(!fw::currentSway().has_value());
    // The graphics of the original and the wind switched off
    fw::beginImage(false, 64, 64);
    BOOST_TEST(!isTreeInWind());
    reg::set(reg::Key::wind_forest, 0);
    fw::beginImage(true, 64, 64);
    BOOST_TEST(!isTreeInWind());
}

BOOST_AUTO_TEST_CASE(ValuesInTheirUnits)
{
    // Defaults (tuned in the game): lean 2 degrees, gusts 7 nodes per second, 26 nodes wide, swing
    // back 24 %, brightening 2 %, a front every 45 s, rigid trunk 65 %; the same as those of the struct
    const fw::Params p = fw::getParams();
    BOOST_TEST(p.tiltDeg == 2.f);
    BOOST_TEST(p.speedNodesPerSec == 7.f);
    BOOST_TEST(p.widthNodes == 26.f);
    BOOST_TEST(p.recoil == 0.24f);
    BOOST_TEST(p.brighten == 0.02f);
    BOOST_TEST(p.gapSeconds == 45.f);
    BOOST_TEST(p.trunkShare == 0.65f);
    const fw::Params defaults;
    BOOST_TEST((p.tiltDeg == defaults.tiltDeg && p.speedNodesPerSec == defaults.speedNodesPerSec
                && p.widthNodes == defaults.widthNodes && p.recoil == defaults.recoil && p.brighten == defaults.brighten
                && p.gapSeconds == defaults.gapSeconds && p.trunkShare == defaults.trunkShare));
    reg::set(reg::Key::wind_forest_trunk_percent, 40);
    BOOST_TEST(fw::getParams().trunkShare == 0.4f);
    reg::set(reg::Key::wind_forest_tilt_deg, 12);
    BOOST_TEST(fw::getParams().tiltDeg == 12.f);
    reg::set(reg::Key::wind_forest_gust_gap_s, 300);
    BOOST_TEST(fw::getParams().gapSeconds == 300.f);
    // The values in units are accepted with the values of the player (sliders of the page of the wind)
    for(const reg::Key key :
        {reg::Key::wind_forest_tilt_deg, reg::Key::wind_forest_speed_nodes_s, reg::Key::wind_forest_width_nodes,
         reg::Key::wind_forest_recoil_percent, reg::Key::wind_forest_brighten_percent, reg::Key::wind_forest_gust_gap_s,
         reg::Key::wind_forest_trunk_percent})
        BOOST_TEST((reg::entry(key).status == reg::Status::Accepted));
}

BOOST_AUTO_TEST_CASE(GustsComeNowAndThen)
{
    constexpr unsigned seed = 1234;
    // Gap 0: the gusts never rest
    BOOST_TEST(fw::getEnvelope(17.3, 0.f, seed) == 1.f);
    // Default gap: calm most of the time, a front now and then, fading in and out without a jump
    const float gap = 120.f;
    const double step = 0.25, total = 7200.;
    unsigned visible = 0, calm = 0, fronts = 0, samples = 0;
    float last = 0.f, maxJump = 0.f, maxEnv = 0.f;
    double lastStart = -1., minSpacing = 1e9, maxSpacing = 0.;
    for(double t = 0.; t < total; t += step, samples++)
    {
        const float e = fw::getEnvelope(t, gap, seed);
        BOOST_REQUIRE(e >= 0.f && e <= 1.f);
        maxJump = std::max(maxJump, std::abs(e - last));
        maxEnv = std::max(maxEnv, e);
        if(e > 0.5f)
            visible++;
        if(e == 0.f)
            calm++;
        if(e > 0.f && last == 0.f)
        {
            fronts++;
            if(lastStart >= 0.)
            {
                minSpacing = std::min(minSpacing, t - lastStart);
                maxSpacing = std::max(maxSpacing, t - lastStart);
            }
            lastStart = t;
        }
        last = e;
    }
    BOOST_TEST(maxEnv == 1.f);
    // Smooth: no step between two frames of a quarter second
    BOOST_TEST(maxJump < 0.1f);
    // About one front per 2 minutes (60 in two hours), between one and three minutes apart
    BOOST_TEST(fronts >= 50u);
    BOOST_TEST(fronts <= 70u);
    BOOST_TEST(minSpacing > 50.);
    BOOST_TEST(maxSpacing < 190.);
    // The share of the time with a gust to see (above half strength) is a fifth or less, the rest mostly calm
    BOOST_TEST(static_cast<double>(visible) / samples < 0.2);
    BOOST_TEST(static_cast<double>(visible) / samples > 0.08);
    BOOST_TEST(static_cast<double>(calm) / samples > 0.7);
    BOOST_TEST_MESSAGE("share with a visible gust (> 0.5): " << 100. * visible / samples << " % of the time, " << fronts
                                                             << " fronts in 2 h");
    // Same time, same seed: same luck; another seed: another luck
    BOOST_TEST(fw::getEnvelope(95., gap, seed) == fw::getEnvelope(95., gap, seed));
    bool differs = false;
    for(double t = 0.; t < 600.; t += 1.)
        differs |= fw::getEnvelope(t, gap, seed) != fw::getEnvelope(t, gap, seed + 1);
    BOOST_TEST(differs);
    // A short gap: fronts overlap without exceeding one
    for(double t = 0.; t < 200.; t += 0.5)
        BOOST_TEST(fw::getEnvelope(t, 5.f, seed) <= 1.f);
}

BOOST_AUTO_TEST_CASE(CalmBetweenTheFrontsHasNoSway)
{
    const PointF size = fw::getGroundSize(128, 128);
    fw::Params params;
    const unsigned seed = fw::getSeed();
    // A time in the calm: the field is zero everywhere
    double calmTime = 0.;
    while(fw::getEnvelope(calmTime, params.gapSeconds, seed) > 0.f
          || fw::getEnvelope(calmTime - fw::RECOIL_LAG_S, params.gapSeconds, seed) > 0.f)
        calmTime += 1.;
    for(int i = 0; i < 20; i++)
    {
        const fw::Sway s = fw::Field(size, calmTime, params).getSway(fw::getGroundPos(i * 5, i * 3));
        BOOST_TEST(s.gust == 0.f);
        BOOST_TEST(s.lean == 0.f);
    }
}

BOOST_AUTO_TEST_CASE(FieldRepeatsWithTheMapAndTravels)
{
    fw::Params params = fw::getParams();
    // (the field itself, without the pauses)
    params.gapSeconds = 0.f;
    const PointF size = fw::getGroundSize(128, 128);
    float maxGust = 0.f, minGust = 1.f;
    for(int i = 0; i < 40; i++)
    {
        const PointF p = fw::getGroundPos(i * 3, i * 5 % 128);
        const double t = i * 0.37;
        const fw::Sway a = fw::Field(size, t, params).getSway(p);
        // Without a seam where the map wraps
        const fw::Sway b = fw::Field(size, t, params).getSway(PointF(p.x + size.x, p.y + size.y));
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
        const fw::Sway s = fw::Field(size, i * 0.25, params).getSway(fw::getGroundPos(10, 10));
        lo = std::min(lo, s.gust);
        hi = std::max(hi, s.gust);
    }
    BOOST_TEST(hi - lo > 0.5f);
}

BOOST_AUTO_TEST_CASE(TrunkStaysAndCrownLeansWithTheWind)
{
    Quad quad;
    fw::Strips strips;
    // (a strong lean, a quarter trunk and much light: large moves to check)
    fw::Params params;
    params.tiltDeg = 9.f;
    params.trunkShare = 0.25f;
    params.brighten = 0.5f;
    fw::Sway sway;
    sway.gust = 1.f;
    sway.lean = 1.f;
    BOOST_REQUIRE(fw::makeStrips(quad.arrays(), sway, params, -1.f, strips));
    // The trunk in one strip, the crown in NUM_CROWN_STRIPS
    BOOST_TEST(strips.numVertices == 4u * (fw::NUM_CROWN_STRIPS + 1u));
    BOOST_TEST(strips.vertices.size() == strips.numVertices * 2u);
    BOOST_TEST(strips.texCoords.size() == strips.numVertices * 2u);
    // (the sprite has a constant color)
    BOOST_TEST(strips.colors.empty());
    BOOST_TEST(strips.lightColors.size() == strips.numVertices * 4u);
    // 80 px high, the lower quarter (y 80 .. 100) is the trunk
    const float trunkTopY = 100.f - 80.f * params.trunkShare;
    float lowestX = 0.f, topX = 0.f, topY = 1e9f, footY = -1e9f;
    for(unsigned i = 0; i < strips.numVertices; i++)
    {
        const float x = strips.vertices[i * 2], y = strips.vertices[i * 2 + 1];
        // The trunk does not move at all
        if(y >= trunkTopY)
            BOOST_TEST((x == 50.f || x == 90.f));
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
    // The crown (60 px) leans by the lean: 60 * tan(lean) px to the left
    BOOST_TEST(topX == 50.f - 60.f * std::tan(params.tiltDeg * 3.14159265f / 180.f),
               boost::test_tools::tolerance(1e-3));
    // The tint of the light grows with the height in the crown: none on the trunk, the brightening at the top; its
    // alpha is that of the sprite
    for(unsigned i = 0; i < strips.numVertices; i++)
    {
        const float y = strips.vertices[i * 2 + 1];
        const float crown = std::max(0.f, (trunkTopY - y) / (trunkTopY - 20.f));
        for(unsigned c = 0; c < 3; c++)
        {
            const auto tint = static_cast<float>(strips.lightColors[i * 4 + c]);
            BOOST_TEST(tint == std::lround(fw::TINT[c] * params.brighten * crown), boost::test_tools::tolerance(0.01));
            if(y >= trunkTopY)
                BOOST_TEST(tint == 0.f);
        }
        BOOST_TEST(strips.lightColors[i * 4 + 3] == 255);
    }
    // Same texture area: the strips cover 0..1
    BOOST_TEST(*std::min_element(strips.texCoords.begin(), strips.texCoords.end()) == 0.f);
    BOOST_TEST(*std::max_element(strips.texCoords.begin(), strips.texCoords.end()) == 1.f);
}

BOOST_AUTO_TEST_CASE(CrownBendsAboveTheRigidTrunk)
{
    constexpr unsigned numSteps = 200;
    for(const float trunk : {0.f, 0.1f, 0.25f, 0.5f, 0.8f})
    {
        // Below the trunk boundary nothing moves, the top moves fully, in between it rises steadily
        BOOST_TEST(fw::getBend(0.f, trunk) == 0.f);
        BOOST_TEST(fw::getBend(trunk, trunk) == 0.f);
        BOOST_TEST(fw::getBend(trunk * 0.5f, trunk) == 0.f);
        BOOST_TEST(fw::getBend(1.f, trunk) == 1.f);
        BOOST_TEST(fw::getCrownShare(1.f, trunk) == 1.f);
        float last = 0.f;
        for(unsigned i = 1; i <= numSteps; i++)
        {
            const float h = static_cast<float>(i) / numSteps;
            const float bend = fw::getBend(h, trunk);
            if(h > trunk)
                BOOST_TEST(bend > last);
            else
                BOOST_TEST(bend == 0.f);
            last = bend;
        }
        // The crown leaves the trunk without a kink: just above the boundary it bends at less than a tenth of the
        // mean slope of the crown (1 / (1 - trunk))
        const float step = 0.01f;
        BOOST_TEST(fw::getBend(trunk + step, trunk) / step < 0.1f / (1.f - trunk));
    }
    // Without a trunk the move grows with the square of the height
    BOOST_TEST(fw::getBend(0.5f, 0.f) == 0.25f);
    // More rigid than allowed: some crown is left
    BOOST_TEST(fw::getBend(0.85f, 1.f) > 0.f);
}

BOOST_AUTO_TEST_CASE(TopMovesNoFurtherThanWithoutATrunk)
{
    Quad quad;
    fw::Sway sway;
    sway.gust = sway.lean = 1.f;
    const auto topMove = [&](const float trunk) {
        fw::Params params;
        params.trunkShare = trunk;
        fw::Strips strips;
        BOOST_TEST_REQUIRE(fw::makeStrips(quad.arrays(), sway, params, 1.f, strips));
        float right = 0.f;
        for(unsigned i = 0; i < strips.numVertices; i++)
            right = std::max(right, strips.vertices[i * 2]);
        return right - 90.f;
    };
    const float whole = topMove(0.f);
    BOOST_TEST(whole > 0.f);
    float last = whole;
    for(const float trunk : {0.1f, 0.25f, 0.5f})
    {
        const float move = topMove(trunk);
        BOOST_TEST(move > 0.f);
        BOOST_TEST(move < last);
        last = move;
    }
}

BOOST_AUTO_TEST_CASE(StripsRunAroundLikeTheQuad)
{
    // Twice signed area of a quad; strips turned the other way round would be culled
    const auto turn = [](const GLfloat* v) {
        float area = 0.f;
        for(unsigned i = 0; i < 4; i++)
        {
            const unsigned j = (i + 1) % 4;
            area += v[i * 2] * v[j * 2 + 1] - v[j * 2] * v[i * 2 + 1];
        }
        return area;
    };
    fw::Sway sway;
    sway.gust = sway.lean = 1.f;
    const fw::Params params;
    // The quad from the top corner down and from the foot up, both ways round
    for(const std::array<GLfloat, 8>& corners : {std::array<GLfloat, 8>{{50, 20, 50, 100, 90, 100, 90, 20}},
                                                 std::array<GLfloat, 8>{{50, 100, 50, 20, 90, 20, 90, 100}},
                                                 std::array<GLfloat, 8>{{90, 20, 90, 100, 50, 100, 50, 20}},
                                                 std::array<GLfloat, 8>{{90, 100, 90, 20, 50, 20, 50, 100}}})
    {
        Quad quad;
        quad.v = corners;
        fw::Strips strips;
        BOOST_TEST_REQUIRE(fw::makeStrips(quad.arrays(), sway, params, -1.f, strips));
        const float quadTurn = turn(quad.v.data());
        for(unsigned k = 0; k < strips.numVertices / 4; k++)
            BOOST_TEST(turn(&strips.vertices[k * 8]) * quadTurn > 0.f);
    }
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

BOOST_AUTO_TEST_CASE(LightFadesWithTheSprite)
{
    Quad quad;
    const fw::Params params;
    fw::Sway sway;
    sway.gust = sway.lean = 1.f;
    fw::Strips opaque, faded;
    BOOST_REQUIRE(fw::makeStrips(quad.arrays(), sway, params, -1.f, opaque));
    auto arrays = quad.arrays();
    arrays.color = {255, 255, 255, 64};
    BOOST_REQUIRE(fw::makeStrips(arrays, sway, params, -1.f, faded));
    BOOST_REQUIRE(faded.lightColors.size() == opaque.numVertices * 4u);
    for(unsigned i = 0; i < opaque.numVertices; i++)
    {
        // The light is as opaque as the sprite: the same tint, the alpha of the sprite
        BOOST_TEST(faded.lightColors[i * 4 + 3] == 64);
        for(unsigned c = 0; c < 3; c++)
            BOOST_TEST(faded.lightColors[i * 4 + c] == opaque.lightColors[i * 4 + c]);
    }
    // A sprite that is not drawn adds no light
    arrays.color = {255, 255, 255, 0};
    fw::Strips hidden;
    BOOST_REQUIRE(fw::makeStrips(arrays, sway, params, -1.f, hidden));
    for(unsigned i = 0; i < hidden.numVertices; i++)
        BOOST_TEST(hidden.lightColors[i * 4 + 3] == 0);
}

BOOST_AUTO_TEST_SUITE_END()
