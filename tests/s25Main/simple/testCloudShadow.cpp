// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlslInterface.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/clouds/CloudShadow.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/frame/FrameContext.h"
#include <boost/test/unit_test.hpp>
#include <array>
#include <cmath>

namespace cs = graphicsMod::cloudShadow;
namespace frame = graphicsMod::frame;
namespace reg = graphicsMod::reg;

namespace {
/// Both switches at their defaults before and after each test
struct Defaults
{
    Defaults() { reset(); }
    ~Defaults() { reset(); }
    static void reset()
    {
        reg::set(reg::Key::cloud_shadow, reg::entry(reg::Key::cloud_shadow).defaultValue);
        reg::set(reg::Key::cloud_shadow_still, reg::entry(reg::Key::cloud_shadow_still).defaultValue);
    }
};
/// Size of a map of 64 x 64 nodes in world pixels
const PointF MAP_SIZE(64.f * 56.f, 64.f * 28.f);
} // namespace

BOOST_FIXTURE_TEST_SUITE(CloudShadowSuite, Defaults)

BOOST_AUTO_TEST_CASE(SubtleByDefaultAndLimitedDarkening)
{
    BOOST_TEST(reg::entry(reg::Key::cloud_shadow).defaultValue == 1);
    BOOST_TEST(cs::isWanted());
    BOOST_TEST(cs::getStrength(0) == 0.f);
    // Darker with the level, but never more than half of the light (the colours of the players stay readable)
    BOOST_TEST(cs::getStrength(1) > 0.f);
    BOOST_TEST(cs::getStrength(2) > cs::getStrength(1));
    BOOST_TEST(cs::getStrength(cs::MAX_LEVEL) <= 0.5f);
    BOOST_TEST(cs::getStrength(9) == cs::getStrength(cs::MAX_LEVEL));
    reg::set(reg::Key::cloud_shadow, 0);
    BOOST_TEST(!cs::isWanted());
}

BOOST_AUTO_TEST_CASE(PatternRepeatsWithTheMap)
{
    // About one cell per CELL_PX, at least one, so the pattern wraps with the map without a seam
    BOOST_TEST(frame::getPatternCells(MAP_SIZE.x, cs::CELL_PX) == 3u);
    BOOST_TEST(frame::getPatternCells(10.f * cs::CELL_PX, cs::CELL_PX) == 10u);
    BOOST_TEST(frame::getPatternCells(100.f, cs::CELL_PX) == 1u);
    BOOST_TEST(frame::getPatternCells(0.f, cs::CELL_PX) == 1u);
}

BOOST_AUTO_TEST_CASE(DriftWrapsIntoTheMap)
{
    const PointF wind = frame::WIND_DIRECTION * cs::WIND_SPEED_PX;
    BOOST_TEST(std::abs(std::hypot(frame::WIND_DIRECTION.x, frame::WIND_DIRECTION.y) - 1.f) < 1e-5f);
    // Towards the right and the back: the shift wraps into [0, size)
    for(const double seconds : {0., 1., 10., 1000., 1e6})
    {
        const PointF drift = cs::getDrift(seconds, wind, MAP_SIZE);
        BOOST_TEST(drift.x >= 0.f);
        BOOST_TEST(drift.x < MAP_SIZE.x);
        BOOST_TEST(drift.y >= 0.f);
        BOOST_TEST(drift.y < MAP_SIZE.y);
    }
    // One second moves by the velocity (a negative part back from the end of the map)
    const PointF oneSecond = cs::getDrift(1., wind, MAP_SIZE);
    BOOST_TEST(std::abs(oneSecond.x - (wind.x < 0.f ? MAP_SIZE.x + wind.x : wind.x)) < 1e-3f);
    BOOST_TEST(std::abs(oneSecond.y - (wind.y < 0.f ? MAP_SIZE.y + wind.y : wind.y)) < 1e-3f);
    // The wind blows towards the upper right like the flags of the original
    BOOST_TEST(frame::WIND_DIRECTION.x > 0.f);
    BOOST_TEST(frame::WIND_DIRECTION.y < 0.f);
    // A whole map later the same shift (the speed does not lose precision in a long session)
    const PointF slow(10.f, 0.f);
    const double period = MAP_SIZE.x / slow.x;
    BOOST_TEST(std::abs(cs::getDrift(1e6 + 3., slow, MAP_SIZE).x - cs::getDrift(1e6 + 3. + period, slow, MAP_SIZE).x)
               < 1e-2f);
}

BOOST_AUTO_TEST_CASE(StillCloudsHaveTimeZero)
{
    reg::set(reg::Key::cloud_shadow_still, 1);
    BOOST_TEST(frame::getWindSeconds() == 0.);
}

BOOST_AUTO_TEST_CASE(ShaderTakesTheValuesOfTheCode)
{
    const glslTest::Interface vs = glslTest::parse(graphicsMod::glsl::Source("light/ObjectShadow.vert.glsl").text());
    const glslTest::Interface fs = glslTest::parse(graphicsMod::glsl::Source("clouds/CloudShadow.frag.glsl").text());
    BOOST_TEST(fs.version == glslTest::MOD_VERSION);
    BOOST_TEST(glslTest::getLinkErrors(vs, fs).empty(), boost::test_tools::per_element());
    const std::set<std::string> uniforms = {"worldCenter", "screenCenter", "worldPerScreen", "mapInvSize",
                                            "cells",       "driftLarge",   "driftSmall",     "strength",
                                            "patternMap",  "hasPatternMap"};
    BOOST_TEST(fs.getUniformNames() == uniforms, boost::test_tools::per_element());
    for(const char* name : {"worldCenter", "screenCenter", "mapInvSize", "cells", "driftLarge", "driftSmall"})
        BOOST_TEST(fs.uniforms.at(name).type == "vec2", name);
    BOOST_TEST(fs.uniforms.at("worldPerScreen").type == "float");
    BOOST_TEST(fs.uniforms.at("strength").type == "float");
    BOOST_TEST(fs.uses("gl_FragCoord"));
    BOOST_TEST(fs.uniforms.at("patternMap").type == "sampler2D");
    BOOST_TEST(fs.uniforms.at("hasPatternMap").type == "float");
    // The pattern map is baked with the layers the pass computes without it
    const glslTest::Interface bake =
      glslTest::parse(graphicsMod::glsl::Source("clouds/CloudShadow.bake.frag.glsl").text());
    BOOST_TEST(bake.version == glslTest::MOD_VERSION);
    BOOST_TEST(glslTest::getLinkErrors(vs, bake).empty(), boost::test_tools::per_element());
    BOOST_TEST((bake.getUniformNames() == std::set<std::string>{"cells", "invSize"}), boost::test_tools::per_element());
    BOOST_TEST(bake.functions.count("cloudLayersOf") == 1u);
    BOOST_TEST(fs.functions.count("cloudLayersOf") == 1u);
}

BOOST_AUTO_TEST_CASE(PatternMapCoversTheMapWithFineTexels)
{
    // A texel per PATTERN_TEXEL_PX ground pixels, much finer than the smallest cells of the pattern
    BOOST_TEST(cs::PATTERN_TEXEL_PX * 4.f <= cs::CELL_PX / 16.f);
    const std::array<unsigned, 2> size = cs::getPatternMapSize(MAP_SIZE);
    BOOST_TEST(size[0] == static_cast<unsigned>(std::ceil(MAP_SIZE.x / cs::PATTERN_TEXEL_PX)));
    BOOST_TEST(size[1] == static_cast<unsigned>(std::ceil(MAP_SIZE.y * frame::GROUND_Y_SCALE / cs::PATTERN_TEXEL_PX)));
    // A huge map stays within the limit, a tiny one gets a texel at least
    const std::array<unsigned, 2> huge = cs::getPatternMapSize(PointF(1024.f * 56.f, 1024.f * 28.f));
    BOOST_TEST(huge[0] == cs::MAX_PATTERN_TEXELS);
    BOOST_TEST(huge[1] == cs::MAX_PATTERN_TEXELS);
    const std::array<unsigned, 2> tiny = cs::getPatternMapSize(PointF(1.f, 1.f));
    BOOST_TEST(tiny[0] == 1u);
    BOOST_TEST(tiny[1] == 1u);
}

BOOST_AUTO_TEST_SUITE_END()
