// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/TerrainShadow.h"
#include "graphicsMod/frame/FrameContext.h"
#include "gameData/MapConsts.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <cmath>
#include <vector>

namespace ts = graphicsMod::terrainShadow;

namespace {
constexpr unsigned W = 32, H = 32;

std::vector<float> flatMap(float height = 50.f)
{
    return std::vector<float>(W * H, height);
}

/// Flat map with one square block of nodes raised by `rise` pixels
std::vector<float> blockMap(unsigned x0, unsigned y0, unsigned size, float rise)
{
    std::vector<float> h = flatMap();
    for(unsigned y = y0; y < y0 + size; y++)
        for(unsigned x = x0; x < x0 + size; x++)
            h[y * W + x] += rise;
    return h;
}

float flatX(unsigned x, unsigned y)
{
    return static_cast<float>(x * TR_W + ((y & 1) ? TR_W / 2 : 0));
}
} // namespace

BOOST_AUTO_TEST_SUITE(TerrainShadowSuite)

BOOST_AUTO_TEST_CASE(FlatGroundIsLit)
{
    ts::Field field;
    field.build(W, H, flatMap(), 2.5f);
    for(unsigned i = 0; i < W * H; i++)
    {
        BOOST_TEST(ts::getLit(field.get(i), 0.f) == 1.f);
        // Only the nearest samples of the ground below the rays widen the edge a bit
        BOOST_TEST(field.get(i).soft < ts::MIN_SOFT + 2.f);
        BOOST_TEST(field.getShadowValue(i) == 64u);
    }
}

BOOST_AUTO_TEST_CASE(HeightOnTheTriangles)
{
    std::vector<float> h(W * H);
    for(unsigned y = 0; y < H; y++)
        for(unsigned x = 0; x < W; x++)
            h[y * W + x] = static_cast<float>((x * 7 + y * 13) % 17) * 5.f;
    ts::Field field;
    field.build(W, H, h, 2.5f);
    const auto at = [&](unsigned x, unsigned y) { return h[(y % H) * W + (x % W)]; };
    for(unsigned y = 2; y < 6; y++)
    {
        for(unsigned x = 2; x < 6; x++)
        {
            // On the nodes
            BOOST_TEST(field.getTerrainHeight(flatX(x, y), static_cast<float>(y * TR_H)) == at(x, y),
                       boost::test_tools::tolerance(1e-3f));
            // Centroid of the triangle (pt, SW, SE) and of (pt, SE, E) as the renderer draws them
            const unsigned sw = (y & 1) ? x : x - 1, se = (y & 1) ? x + 1 : x;
            const float cx1 = (flatX(x, y) + flatX(sw, y + 1) + flatX(se, y + 1)) / 3.f;
            const float cy1 = (static_cast<float>(y * TR_H) + 2.f * static_cast<float>((y + 1) * TR_H)) / 3.f;
            BOOST_TEST(field.getTerrainHeight(cx1, cy1) == (at(x, y) + at(sw, y + 1) + at(se, y + 1)) / 3.f,
                       boost::test_tools::tolerance(1e-3f));
            const float cx2 = (flatX(x, y) + flatX(se, y + 1) + flatX(x + 1, y)) / 3.f;
            const float cy2 = (2.f * static_cast<float>(y * TR_H) + static_cast<float>((y + 1) * TR_H)) / 3.f;
            BOOST_TEST(field.getTerrainHeight(cx2, cy2) == (at(x, y) + at(se, y + 1) + at(x + 1, y)) / 3.f,
                       boost::test_tools::tolerance(1e-3f));
        }
    }
    // Wraps around the map
    BOOST_TEST(field.getTerrainHeight(flatX(1, 2) + static_cast<float>(W * TR_W), static_cast<float>(2 * TR_H))
                 == at(1, 2),
               boost::test_tools::tolerance(1e-3f));
}

BOOST_AUTO_TEST_CASE(ShadowBehindABlock)
{
    // Block of 4x4 nodes 100 px high; the sun is at the front left (screen: left and down), the shadow falls to the
    // right and up
    const float rise = 100.f, length = 2.5f;
    ts::Field field;
    field.build(W, H, blockMap(10, 16, 4, rise), length);
    // Right behind the block (one node to the right on its top row): deep in the shadow
    const ts::NodeShadow& behind = field.get(16 * W + 14);
    BOOST_TEST(behind.height > 0.f);
    BOOST_TEST(ts::getLit(behind, 0.f) == 0.f);
    // Its shadow height is about the block minus the rise of the ray to the block, with the soft edge from the spread
    BOOST_TEST(behind.height < rise);
    BOOST_TEST(behind.soft > ts::MIN_SOFT);
    // In front of the block (sun side: left and below) everything is lit
    for(unsigned x = 4; x < 10; x++)
        BOOST_TEST(ts::getLit(field.get(21 * W + x), 0.f) == 1.f);
    // The shadow height falls with the distance behind the block, and ends
    float last = behind.height;
    unsigned x = 15;
    for(; x < W; x++)
    {
        const ts::NodeShadow& s = field.get(16 * W + x);
        if(s.height <= 0.f)
            break;
        BOOST_TEST(s.height <= last + 1e-3f);
        last = s.height;
    }
    BOOST_TEST(x < W);
    // A longer shadow per pixel of height reaches farther
    ts::Field longer;
    longer.build(W, H, blockMap(10, 16, 4, rise), 4.f);
    BOOST_TEST(longer.get(16 * W + 16).height > field.get(16 * W + 16).height);
    // The top of an object standing behind the block gets the sun: lit above the shadow height
    BOOST_TEST(ts::getLit(behind, behind.height + behind.soft) == 1.f);
    BOOST_TEST(ts::getLit(behind, behind.height) == 0.5f);
}

BOOST_AUTO_TEST_CASE(ContinuousOverTheMap)
{
    // A ridge: the shadow heights of neighbouring nodes change smoothly (no steps from the sampling)
    std::vector<float> h = flatMap();
    for(unsigned y = 0; y < H; y++)
        for(unsigned x = 8; x < 12; x++)
            h[y * W + x] += 150.f - 30.f * std::abs(static_cast<float>(x) - 9.5f);
    ts::Field field;
    field.build(W, H, h, 2.5f);
    for(unsigned y = 4; y < 28; y++)
    {
        const float a = field.get(y * W + 14).height, b = field.get((y + 1) * W + 14).height;
        BOOST_TEST(std::abs(a - b) < 40.f);
    }
}

BOOST_AUTO_TEST_CASE(UpdateEqualsBuild)
{
    std::vector<float> h = blockMap(10, 16, 4, 100.f);
    ts::Field field;
    field.build(W, H, h, 2.5f);
    // The leveller lowers two nodes of the block and raises one far away
    h[17 * W + 12] -= 60.f;
    h[18 * W + 13] -= 40.f;
    h[4 * W + 25] += 30.f;
    const unsigned computed = field.update({17 * W + 12, 18 * W + 13, 4 * W + 25}, h);
    BOOST_TEST(computed > 0u);
    BOOST_TEST(computed < W * H);
    ts::Field fresh;
    fresh.build(W, H, h, 2.5f);
    for(unsigned i = 0; i < W * H; i++)
    {
        BOOST_TEST(field.get(i).height == fresh.get(i).height);
        BOOST_TEST(field.get(i).soft == fresh.get(i).soft);
    }
}

BOOST_AUTO_TEST_CASE(SlopeShadingAsTheOriginal)
{
    // World::recalcShadow: 64 + 9 * NE - 3 * (x-2) - 6 * W - 9 * (south west, two away), in altitude units
    std::vector<float> h = flatMap(50.f);
    const unsigned x = 10, y = 11;                   // odd row
    h[(y - 1) * W + (x + 1)] += 2.f * HEIGHT_FACTOR; // north east
    h[y * W + (x - 1)] += 1.f * HEIGHT_FACTOR;       // west
    h[(y + 1) * W + (x - 1)] += 3.f * HEIGHT_FACTOR; // getNeighbour2 11
    ts::Field field;
    field.build(W, H, h, 2.5f);
    BOOST_TEST(field.getShadowValue(y * W + x) == static_cast<unsigned>(64 + 18 - 6 - 27));
    BOOST_TEST(ts::getNodeShade(64) == 1.f);
    BOOST_TEST(ts::getNodeShade(0) < 0.4f);
}

BOOST_AUTO_TEST_CASE(GroundFactor)
{
    // Off or in the sun: nothing changes
    BOOST_TEST(ts::getGroundFactor(0.f, 1.f, 0) == 1.f);
    BOOST_TEST(ts::getGroundFactor(1.f, 1.f, 3) == 1.f);
    // Flat ground in the shadow: the shade of the level
    for(unsigned level = 1; level <= ts::MAX_LEVEL; level++)
        BOOST_TEST(ts::getGroundFactor(0.f, 1.f, level) == ts::SHADE[level], boost::test_tools::tolerance(1e-5f));
    // A sunny slope (brighter than flat) loses more, a slope already darker than the shade nothing
    BOOST_TEST(ts::getGroundFactor(0.f, 1.2f, 2) < ts::SHADE[2]);
    BOOST_TEST(ts::getGroundFactor(0.f, 0.4f, 2) == 1.f);
    // Half shadow: half way
    BOOST_TEST(ts::getGroundFactor(0.5f, 1.f, 2) == 1.f - 0.5f * (1.f - ts::SHADE[2]),
               boost::test_tools::tolerance(1e-5f));
    // Levels get darker; the length is level 2 of the removed setting "terrain_shadow_length"
    for(unsigned level = 1; level < ts::MAX_LEVEL; level++)
        BOOST_TEST(ts::SHADE[level + 1] < ts::SHADE[level]);
    BOOST_TEST(ts::LENGTH == 2.5f);
}

BOOST_AUTO_TEST_CASE(Switches)
{
    ts::setLevel(9);
    BOOST_TEST(ts::getLevel() == ts::MAX_LEVEL);
    ts::setLevel(0);
    BOOST_TEST(!ts::isShown(graphicsMod::frame::current()));
}

BOOST_AUTO_TEST_SUITE_END()
