// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlslInterface.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/lavafoot/LavaFoot.h"
#include <boost/test/unit_test.hpp>
#include <array>
#include <string>

namespace lf = graphicsMod::lavaFoot;
namespace reg = graphicsMod::reg;

namespace {
const reg::Entry& entryOf(const char* key)
{
    const reg::Entry* const entry = reg::find(key);
    BOOST_TEST_REQUIRE(entry);
    return *entry;
}
const reg::Entry& setting()
{
    return entryOf(lf::SETTING_KEY);
}
const reg::Entry& ringSetting()
{
    return entryOf(lf::RING_KEY);
}

void resetSettings()
{
    reg::set(reg::keyOf(setting()), setting().defaultValue);
    reg::set(reg::keyOf(ringSetting()), ringSetting().defaultValue);
}

struct SwitchFixture
{
    SwitchFixture() { resetSettings(); }
    ~SwitchFixture() { resetSettings(); }
};

/// A sprite of 20 x 40 world pixels at (100, 50) as the sprite classes set it up: top left, bottom left, bottom right,
/// top right, its texture the right half of an atlas
constexpr std::array<float, 8> VERTICES = {100.f, 50.f, 100.f, 90.f, 120.f, 90.f, 120.f, 50.f};
constexpr std::array<float, 8> TEX_COORDS = {0.5f, 0.f, 0.5f, 1.f, 1.f, 1.f, 1.f, 0.f};

graphicsMod::frame::SpriteArrays spriteArrays()
{
    graphicsMod::frame::SpriteArrays arrays;
    arrays.vertices = VERTICES.data();
    arrays.texCoords = TEX_COORDS.data();
    return arrays;
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(LavaFootSuite, SwitchFixture)

BOOST_AUTO_TEST_CASE(OffByDefault)
{
    const reg::Entry& e = setting();
    const reg::Entry& ring = ringSetting();
    BOOST_TEST(e.defaultValue == 0);
    BOOST_TEST(e.onValue == 1);
    BOOST_TEST(ring.maxValue == static_cast<int>(lf::MAX_PERCENT));
    BOOST_TEST(ring.defaultValue > 0);
    BOOST_TEST(std::string(ring.dependsOn) == lf::SETTING_KEY);
    // Off: no ring whatever its strength
    BOOST_TEST(lf::getRingPercent() == 0u);
    BOOST_TEST(!lf::isInLava());
    reg::set(reg::keyOf(e), e.onValue);
    BOOST_TEST(lf::getRingPercent() == static_cast<unsigned>(ring.defaultValue));
    reg::set(reg::keyOf(ring), 30);
    BOOST_TEST(lf::getRingPercent() == 30u);
    // (outside of a node in the lava nothing changes)
    BOOST_TEST(!lf::isInLava());
}

BOOST_AUTO_TEST_CASE(OnlyANodeInTheLavaTakesIt)
{
    // The shore keeps its rocks as they are, in the melt they take the full effect
    for(unsigned n = 0; n <= 2; n++)
        BOOST_TEST(lf::getStrength(n) == 0.f);
    BOOST_TEST(lf::getStrength(3) > 0.f);
    BOOST_TEST(lf::getStrength(4) > lf::getStrength(3));
    BOOST_TEST(lf::getStrength(4) < 1.f);
    BOOST_TEST(lf::getStrength(5) == 1.f);
    BOOST_TEST(lf::getStrength(6) == 1.f);
}

BOOST_AUTO_TEST_CASE(QuadOfASpriteAndItsMargin)
{
    const lf::Quad q = lf::getQuad(spriteArrays());
    BOOST_TEST(q.x0 == 100.f);
    BOOST_TEST(q.x1 == 120.f);
    BOOST_TEST(q.y0 == 50.f);
    BOOST_TEST(q.y1 == 90.f);
    BOOST_TEST(q.u0 == 0.5f);
    BOOST_TEST(q.u1 == 1.f);
    BOOST_TEST(q.v0 == 0.f);
    BOOST_TEST(q.v1 == 1.f);
    // Wider to the sides and lower, the top stays; the texture coordinates go on at the same rate
    const lf::Quad e = lf::extend(q, 2.f);
    BOOST_TEST(e.x0 == 98.f);
    BOOST_TEST(e.x1 == 122.f);
    BOOST_TEST(e.y0 == 50.f);
    BOOST_TEST(e.y1 == 92.f);
    BOOST_TEST(e.u0 == 0.45f, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(e.u1 == 1.05f, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(e.v0 == 0.f);
    BOOST_TEST(e.v1 == 1.05f, boost::test_tools::tolerance(1e-6f));
}

BOOST_AUTO_TEST_CASE(ShaderReadsWhatTheCodeSets)
{
    const glslTest::Interface fs = glslTest::parse(graphicsMod::glsl::Source("lavafoot/LavaFoot.frag.glsl").text());
    const glslTest::Interface vs = glslTest::parse(graphicsMod::glsl::Source("lavafoot/LavaFoot.vert.glsl").text());
    BOOST_TEST(fs.version == glslTest::MOD_VERSION);
    BOOST_TEST(vs.version == glslTest::MOD_VERSION);
    BOOST_TEST(glslTest::getLinkErrors(vs, fs).empty(), boost::test_tools::per_element());
    const std::map<std::string, glslTest::Variable> expected = {
      {"tex", {"sampler2D", 0}},  {"uvRect", {"vec4", 0}},    {"uvPerWorld", {"vec2", 0}},
      {"minAlpha", {"float", 0}}, {"strength", {"float", 0}}, {"ringStrength", {"float", 0}},
      {"node", {"vec2", 0}}};
    BOOST_TEST((fs.uniforms == expected));
    // The quad drawn reaches as far as the ring
    BOOST_TEST(fs.constants.at("RING_RADIUS") + fs.constants.at("RING_SOFTNESS") == lf::getRingReach(),
               boost::test_tools::tolerance(1e-6));
}

BOOST_AUTO_TEST_SUITE_END()
