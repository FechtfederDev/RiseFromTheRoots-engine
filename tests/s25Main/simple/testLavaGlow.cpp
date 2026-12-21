// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlslInterface.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/TerrainLavaGround.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/lavaglow/LavaGlow.h"
#include <boost/test/unit_test.hpp>
#include <array>
#include <cmath>
#include <set>
#include <string>
#include <vector>

namespace lg = graphicsMod::lavaGlow;
namespace reg = graphicsMod::reg;

namespace {
/// All switches of the glow at their defaults before and after each test, without a field
struct Defaults
{
    Defaults() { reset(); }
    ~Defaults() { reset(); }
    static void reset()
    {
        for(const reg::Key key :
            {reg::Key::lava_glow, reg::Key::lava_glow_reach_nodes, reg::Key::lava_glow_strength_percent,
             reg::Key::lava_glow_flicker_percent, reg::Key::lava_glow_period_s})
            reg::set(key, reg::entry(key).defaultValue);
        lg::setField(0, 0, {});
    }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(LavaGlowSuite, Defaults)

BOOST_AUTO_TEST_CASE(OffByDefaultAndWithoutLava)
{
    // Default 0: the pass does not run and the picture is as before
    BOOST_TEST(reg::entry(reg::Key::lava_glow).defaultValue == 0);
    BOOST_TEST(!lg::isWanted());
    // On, but a map without lava (empty field): nothing to do
    reg::set(reg::Key::lava_glow, 1);
    BOOST_TEST(!lg::isWanted());
    lg::setField(4, 4, std::vector<uint8_t>(16, 255));
    BOOST_TEST(lg::isWanted());
    lg::setField(0, 0, {});
    BOOST_TEST(!lg::isWanted());
}

BOOST_AUTO_TEST_CASE(ValuesInTheirUnits)
{
    // Defaults: reach 8 nodes, strength 55 %, flicker depth 35 %, period 6 s
    const lg::Params p = lg::getParams();
    BOOST_TEST(p.reachNodes == 8.f);
    BOOST_TEST(p.strength == 0.55f);
    BOOST_TEST(p.flickerDepth == 0.35f);
    BOOST_TEST(p.flickerPeriodSec == 6.f);
    reg::set(reg::Key::lava_glow_reach_nodes, 12);
    reg::set(reg::Key::lava_glow_strength_percent, 80);
    reg::set(reg::Key::lava_glow_flicker_percent, 10);
    reg::set(reg::Key::lava_glow_period_s, 4);
    const lg::Params q = lg::getParams();
    BOOST_TEST(q.reachNodes == 12.f);
    BOOST_TEST(q.strength == 0.8f);
    BOOST_TEST(q.flickerDepth == 0.1f);
    BOOST_TEST(q.flickerPeriodSec == 4.f);
    // The reach never exceeds what the field holds
    BOOST_TEST(reg::entry(reg::Key::lava_glow_reach_nodes).maxValue <= static_cast<int>(lg::MAX_REACH_NODES));
}

BOOST_AUTO_TEST_CASE(GlowFallsWithTheDistance)
{
    BOOST_TEST(lg::getGlow(0.f, 8.f) == 1.f);
    BOOST_TEST(lg::getGlow(8.f, 8.f) == 0.f);
    BOOST_TEST(lg::getGlow(20.f, 8.f) == 0.f);
    BOOST_TEST(lg::getGlow(4.f, 8.f) == 0.25f);
    float last = 2.f;
    for(float d = 0.f; d <= 8.f; d += 0.5f)
    {
        const float g = lg::getGlow(d, 8.f);
        BOOST_TEST(g <= last);
        last = g;
    }
    // A longer reach lights a place further away
    BOOST_TEST(lg::getGlow(6.f, 12.f) > lg::getGlow(6.f, 8.f));
    BOOST_TEST(lg::getGlow(1.f, 0.f) == 0.f);
}

BOOST_AUTO_TEST_CASE(FlickerIsCalmBoundedAndPeriodic)
{
    const float depth = 0.35f, period = 6.f;
    float lowest = 2.f, highest = -1.f, biggestStep = 0.f, last = lg::getFlicker(0., 0.3f, depth, period);
    // Every tenth of a second over a minute at three places: never darker than 1 - depth, never brighter than 1
    for(const float phase : {0.1f, 0.5f, 0.9f})
    {
        for(int i = 0; i <= 600; i++)
        {
            const float f = lg::getFlicker(i * 0.1, phase, depth, period);
            lowest = std::min(lowest, f);
            highest = std::max(highest, f);
            if(i > 0 && phase == 0.1f)
                biggestStep = std::max(biggestStep, std::abs(f - last));
            last = f;
        }
    }
    BOOST_TEST(lowest >= 1.f - depth - 1e-5f);
    BOOST_TEST(highest <= 1.f + 1e-5f);
    // Really moves, but slowly: no jump of more than a tenth of the light within a tenth of a second
    BOOST_TEST(lowest < 1.f - 0.5f * depth);
    BOOST_TEST(biggestStep < 0.1f);
    // Depth 0: constant
    BOOST_TEST(lg::getFlicker(12.34, 0.7f, 0.f, period) == 1.f);
    // Neighbouring places differ in phase, the same place repeats when both swings have run whole turns (17 x 6 s
    // = 10 x 10.2 s: the second swing runs 1.7 times as long)
    BOOST_TEST(std::abs(lg::getFlicker(3., 0.1f, depth, period) - lg::getFlicker(3., 0.6f, depth, period)) > 0.01f);
    BOOST_TEST(lg::getFlicker(3., 0.4f, depth, period) == lg::getFlicker(3. + 10. * period * 1.7, 0.4f, depth, period),
               boost::test_tools::tolerance(1e-4));
}

BOOST_AUTO_TEST_CASE(FieldHoldsTheDistanceOverTheLongReach)
{
    // 16 x 16 nodes, one lava node: the byte of a node k steps away is 1 - k / MAX_REACH, its distance k again
    const unsigned w = 16, h = 16;
    std::vector<bool> lava(w * h, false);
    lava[8 * w + 8] = true;
    const auto field = graphicsMod::terrainLavaGround::makeNearField(w, h, lava, lg::MAX_REACH_NODES);
    BOOST_TEST(field[8 * w + 8] == 255);
    BOOST_TEST(lg::getDistanceOfByte(field[8 * w + 8]) == 0.f);
    // (a neighbour of the odd row is one step away)
    BOOST_TEST(lg::getDistanceOfByte(field[8 * w + 9]) == 1.f, boost::test_tools::tolerance(0.01f));
    BOOST_TEST(lg::getDistanceOfByte(field[8 * w + 12]) == 4.f, boost::test_tools::tolerance(0.01f));
    // The cobble ground keeps its reach of three nodes
    BOOST_TEST(graphicsMod::terrainLavaGround::makeNearField(w, h, lava)[8 * w + 9] == 170);
}

BOOST_AUTO_TEST_CASE(ShaderTakesTheValuesOfTheCode)
{
    const glslTest::Interface vs = glslTest::parse(graphicsMod::glsl::Source("light/ObjectShadow.vert.glsl").text());
    const glslTest::Interface fs = glslTest::parse(graphicsMod::glsl::Source("lavaglow/LavaGlow.frag.glsl").text());
    BOOST_TEST(fs.version == glslTest::MOD_VERSION);
    BOOST_TEST(glslTest::getLinkErrors(vs, fs).empty(), boost::test_tools::per_element());
    const std::set<std::string> uniforms = {"field",    "worldCenter", "screenCenter", "worldPerScreen",
                                            "fieldMap", "mapInvSize",  "cells",        "glow",
                                            "time",     "groundScale", "maxReach"};
    BOOST_TEST(fs.getUniformNames() == uniforms, boost::test_tools::per_element());
    BOOST_TEST(fs.uniforms.at("field").type == "sampler2D");
    BOOST_TEST(fs.uniforms.at("glow").type == "vec3");
    BOOST_TEST(fs.uniforms.at("time").type == "vec2");
    BOOST_TEST(fs.uniforms.at("fieldMap").type == "vec4");
    BOOST_TEST(fs.uses("gl_FragCoord"));
}

BOOST_AUTO_TEST_SUITE_END()
