// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlslInterface.h"
#include "graphicsMod/TerrainMountain.h"
#include "graphicsMod/frame/FrameContext.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace mtn = graphicsMod::terrainMountain;
namespace frame = graphicsMod::frame;

namespace {
/// Altitudes of a map of w x h nodes from a function of the ground position
template<class F>
std::vector<float> makeAltitude(unsigned w, unsigned h, F f)
{
    std::vector<float> alt(w * h);
    for(unsigned y = 0; y < h; y++)
        for(unsigned x = 0; x < w; x++)
            alt[y * w + x] = f(x * frame::NODE_DX + ((y & 1u) ? frame::NODE_DX / 2 : 0.f), y * mtn::NODE_DY);
    return alt;
}
} // namespace

BOOST_AUTO_TEST_SUITE(TerrainMountainSuite)

BOOST_AUTO_TEST_CASE(OriginalShadeAndLight)
{
    // (the shade and light of a vertex reach the fragment shader as a varying of the terrain program)
    BOOST_TEST((glslTest::parse(mtn::getGlsl()).varyings.at("vMount") == glslTest::Variable{"vec4"}));
    BOOST_TEST(mtn::getOriginalShade(64.f) == 1.f, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(mtn::getOriginalShade(0.f) < mtn::getOriginalShade(64.f));
    BOOST_TEST(mtn::getOriginalShade(128.f) > mtn::getOriginalShade(64.f));
    const auto& l = mtn::getLight();
    BOOST_TEST(std::sqrt(l[0] * l[0] + l[1] * l[1] + l[2] * l[2]) == 1.f, boost::test_tools::tolerance(1e-5f));
    // (from the front left, above the ground)
    BOOST_TEST(l[0] < 0.f);
    BOOST_TEST(l[1] > 0.f);
    BOOST_TEST(l[2] > 0.f);
    // (on the ground towards the sun of the frame)
    const std::array<float, 2> sun = graphicsMod::frame::getSunOnGround();
    const float horiz = std::hypot(l[0], l[1]);
    BOOST_TEST(l[0] / horiz == sun[0], boost::test_tools::tolerance(1e-5f));
    BOOST_TEST(l[1] / horiz == sun[1], boost::test_tools::tolerance(1e-5f));
}

BOOST_AUTO_TEST_CASE(FlatGroundKeepsTheOriginal)
{
    const unsigned w = 16, h = 16;
    mtn::Field field;
    field.build(w, h, std::vector<float>(w * h, 10.f), std::vector<float>(w * h, 64.f));
    BOOST_TEST_REQUIRE(!field.empty());
    for(unsigned i = 0; i < w * h; i++)
    {
        BOOST_TEST(field.get(i).shade == 1.f, boost::test_tools::tolerance(1e-5f));
        BOOST_TEST(field.get(i).steep == 0.f, boost::test_tools::tolerance(1e-6f));
        BOOST_TEST(field.getCastShadow(i) == 0.f);
        BOOST_TEST(field.get(i).height == 10.f * mtn::HEIGHT_PER_UNIT, boost::test_tools::tolerance(1e-4f));
    }
    // Wrong sizes: empty
    mtn::Field bad;
    bad.build(w, h, std::vector<float>(3, 0.f), std::vector<float>(w * h, 64.f));
    BOOST_TEST(bad.empty());
}

BOOST_AUTO_TEST_CASE(SlopesTowardsTheLightAreLighterAndPeaksCastShadows)
{
    // A round mountain in the middle of a map that wraps
    const unsigned w = 32, h = 32;
    const float cx = 16 * frame::NODE_DX, cy = 16 * mtn::NODE_DY;
    const auto alt = makeAltitude(w, h, [&](float x, float y) {
        const float d = std::sqrt((x - cx) * (x - cx) + (y - cy) * (y - cy)) / frame::NODE_DX;
        return 60.f * std::exp(-d * d / 8.f);
    });
    mtn::Field field;
    field.build(w, h, alt, std::vector<float>(w * h, 64.f));
    // Nodes 3 to the left (towards the light) and 3 to the right (away from it) of the top
    const unsigned left = 16 * w + 13, right = 16 * w + 19, top = 16 * w + 16, far = 0;
    BOOST_TEST(field.getSlopeLight(left) > 1.1f);
    BOOST_TEST(field.getSlopeLight(right) < 0.9f);
    BOOST_TEST(field.get(left).shade > field.get(right).shade);
    BOOST_TEST(field.get(left).steep > 0.2f);
    // The side away from the light lies in the shadow of the mountain, the side towards it not
    BOOST_TEST(field.getCastShadow(right) > 0.5f);
    BOOST_TEST(field.getCastShadow(left) < 0.1f);
    // The top is exposed, the plain far away is not
    BOOST_TEST(field.get(top).exposure > 0.8f);
    BOOST_TEST(field.get(far).exposure < 0.4f);
    BOOST_TEST(field.get(top).height > field.get(far).height);
}

BOOST_AUTO_TEST_CASE(RefreshMatchesBuild)
{
    const unsigned w = 40, h = 40;
    auto alt =
      makeAltitude(w, h, [](float x, float y) { return 20.f + 8.f * std::sin(x / 140.f) * std::cos(y / 110.f); });
    mtn::Field field;
    field.build(w, h, alt, std::vector<float>(w * h, 64.f));
    // The game levels the ground around a node
    std::vector<unsigned> changed;
    for(const unsigned i : {20u * w + 20, 20u * w + 21, 21u * w + 20})
    {
        alt[i] += 3.f;
        changed.push_back(i);
    }
    field.refresh(changed, alt, std::vector<float>(w * h, 64.f));
    mtn::Field fresh;
    fresh.build(w, h, alt, std::vector<float>(w * h, 64.f));
    for(unsigned i = 0; i < w * h; i++)
    {
        // (exposure: the range of heights of the map stays as built, same here since the change is inside it)
        BOOST_TEST(field.get(i).shade == fresh.get(i).shade, boost::test_tools::tolerance(1e-4f));
        BOOST_TEST(field.get(i).height == fresh.get(i).height, boost::test_tools::tolerance(1e-4f));
        BOOST_TEST(field.get(i).steep == fresh.get(i).steep, boost::test_tools::tolerance(1e-4f));
        BOOST_TEST(field.get(i).exposure == fresh.get(i).exposure, boost::test_tools::tolerance(1e-4f));
    }
}

BOOST_AUTO_TEST_CASE(EdgeZoneOfTheRock)
{
    // Rock only in the middle of 8 x 8 nodes: 0 deep in it, 1 away from it, damping as the former edge level 2
    constexpr unsigned w = 8, h = 8;
    std::vector<float> share(w * h, 0.f);
    for(unsigned y = 2; y < 6; y++)
        for(unsigned x = 2; x < 6; x++)
            share[y * w + x] = 1.f;
    const std::vector<float> zone = graphicsMod::terrainMountain::getEdgeZone(w, h, share);
    BOOST_TEST_REQUIRE(zone.size() == w * h);
    BOOST_TEST(zone[3 * w + 3] == 0.f);
    BOOST_TEST(zone[0] == 1.f);
    BOOST_TEST(graphicsMod::terrainMountain::getEdgeZone(w, h, {}) == std::vector<float>(w * h, 1.f));
    graphicsMod::terrainMountain::NodeField f{10.f, 1.f, 1.f, 1.f};
    graphicsMod::terrainMountain::applyEdgeZone(f, 1.f);
    BOOST_TEST(f.exposure == 1.f - 0.45f * 0.8f, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(f.steep == 1.f - 0.9f * 0.8f, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(f.height == 10.f);
    graphicsMod::terrainMountain::NodeField g{10.f, 1.f, 1.f, 1.f};
    graphicsMod::terrainMountain::applyEdgeZone(g, 0.f);
    BOOST_TEST(g.exposure == 1.f);
}

BOOST_AUTO_TEST_SUITE_END()
