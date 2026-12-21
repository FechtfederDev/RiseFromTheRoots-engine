// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlslInterface.h"
#include "graphicsMod/SoftRoads.h"
#include "graphicsMod/core/WorldNoise.h"
#include "graphicsMod/frame/FrameContext.h"
#include <boost/test/unit_test.hpp>
#include <array>
#include <cmath>
#include <set>
#include <string>
#include <vector>

namespace sr = graphicsMod::softRoads;

namespace {
float luma(const std::array<float, 3>& c)
{
    return 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2];
}

sr::Segment seg(float x0, float y0, float x1, float y1, unsigned group = 0)
{
    return sr::Segment{{{x0, y0}}, {{x1, y1}}, 0.8f, 1.f, group};
}

/// The end of piece i at the node (0: from, 1: to) as it is in all four corners of its quad
std::array<float, 4> endOf(const std::vector<sr::Vertex>& quads, unsigned i, unsigned e)
{
    const std::array<float, 4> res = e == 0 ? quads[i * 4].end0 : quads[i * 4].end1;
    for(unsigned k = 1; k < 4; k++)
        BOOST_TEST((e == 0 ? quads[i * 4 + k].end0 : quads[i * 4 + k].end1) == res);
    return res;
}
std::array<float, 2> splitOf(const std::vector<sr::Vertex>& quads, unsigned i, unsigned e)
{
    const auto& s = quads[i * 4].split;
    return e == 0 ? std::array<float, 2>{{s[0], s[1]}} : std::array<float, 2>{{s[2], s[3]}};
}
} // namespace

BOOST_AUTO_TEST_SUITE(SoftRoadsSuite)

BOOST_AUTO_TEST_CASE(PaletteFromTexture)
{
    std::vector<std::array<uint8_t, 4>> px = {
      {{200, 180, 150, 255}}, {{100, 80, 60, 255}}, {{150, 130, 100, 255}}, {{0, 0, 0, 0}}, {{255, 0, 0, 0}}};
    const sr::Palette p = sr::makePalette(px);
    // Transparent pixels are left out: the mean is that of the three opaque ones
    BOOST_TEST(std::abs(p.mid[0] - 150.f / 255.f) < 1e-5f);
    BOOST_TEST(std::abs(p.mid[2] - 310.f / 3.f / 255.f) < 1e-5f);
    BOOST_TEST(luma(p.dark) < luma(p.mid));
    BOOST_TEST(luma(p.mid) < luma(p.light));
    BOOST_TEST(std::abs(p.dark[0] - 100.f / 255.f) < 1e-5f);
    BOOST_TEST(std::abs(p.light[0] - 200.f / 255.f) < 1e-5f);
    // Nothing opaque: black
    const sr::Palette none = sr::makePalette({{{10, 20, 30, 0}}});
    BOOST_TEST(luma(none.mid) == 0.f);
}

BOOST_AUTO_TEST_CASE(Switches)
{
    BOOST_TEST(sr::isEnabled());
    sr::setEnabled(false);
    BOOST_TEST(!sr::isEnabled());
    sr::setEnabled(true);
    sr::setRound(sr::DEFAULT_ROUND);
    sr::setRound(7);
    BOOST_TEST(sr::getRound() == sr::MAX_ROUND);
    sr::setRound(sr::DEFAULT_ROUND);
    sr::setDetail(9);
    BOOST_TEST(sr::getDetail() == sr::MAX_DETAIL);
    sr::setDetail(sr::DEFAULT_DETAIL);
    sr::setWild(sr::DEFAULT_WILD);
    sr::setWild(9);
    BOOST_TEST(sr::getWild() == sr::MAX_WILD);
    sr::setWild(sr::DEFAULT_WILD);
    // Stage 0 is the clean look of the first version, the others grow; stage 3 ("stark") is the default, stage 4
    // is kept for comparisons only
    BOOST_TEST(sr::DEFAULT_WILD == 3u);
    BOOST_TEST(sr::MAX_WILD == 4u);
    BOOST_TEST(sr::getWildFactor(0) == 0.f);
    BOOST_TEST(sr::getWildFactor(1) < sr::getWildFactor(2));
    BOOST_TEST(sr::getWildFactor(2) < sr::getWildFactor(3));
    BOOST_TEST(sr::getWildFactor(3) < sr::getWildFactor(4));
    // Structural holes: own switch, independent of the wild stage, default on
    BOOST_TEST(sr::getHoles() == sr::DEFAULT_HOLES);
    sr::setHoles(false);
    BOOST_TEST(!sr::getHoles());
    sr::setHoles(true);
    BOOST_TEST(sr::getHoles());
    // No rounding at stage 0, a few pixels at most (carriers walk straight from node to node)
    BOOST_TEST(sr::getMaxDeviation(0) == 0.f);
    BOOST_TEST(sr::getMaxDeviation(1) > 0.f);
    BOOST_TEST(sr::getMaxDeviation(2) > sr::getMaxDeviation(1));
    BOOST_TEST(sr::getMaxDeviation(2) <= 5.f);
    BOOST_TEST(sr::getDetailFactor(0) < sr::getDetailFactor(1));
    BOOST_TEST(sr::getDetailFactor(1) < sr::getDetailFactor(2));
    // Not shown without the world look (and without the CMake option)
    BOOST_TEST(!sr::isShown(graphicsMod::frame::current()));
}

BOOST_AUTO_TEST_CASE(StraightRoadIsSplitNotRounded)
{
    // Three pieces east along a row of nodes (56 pixels apart): two nodes where the road goes on
    const std::vector<sr::Segment> segs = {seg(0, 100, 56, 100), seg(56, 100, 112, 100), seg(112, 100, 168, 100)};
    const auto [quads, st] = sr::buildQuads(segs, {}, sr::getMaxDeviation(1), 6.f);
    BOOST_TEST_REQUIRE(quads.size() == 12u);
    BOOST_TEST(st.segments == 3u);
    BOOST_TEST(st.bends == 2u);
    BOOST_TEST(st.rounded == 0u);
    BOOST_TEST(st.maxDeviation == 0.f);
    // Road ends: caps; inner nodes: split, the two pieces with exactly opposite normals
    BOOST_TEST(endOf(quads, 0, 0)[3] == sr::END_CAP);
    BOOST_TEST(endOf(quads, 2, 1)[3] == sr::END_CAP);
    BOOST_TEST(endOf(quads, 0, 1)[3] == sr::END_SPLIT);
    BOOST_TEST(endOf(quads, 1, 0)[3] == sr::END_SPLIT);
    const auto a = splitOf(quads, 0, 1), b = splitOf(quads, 1, 0);
    BOOST_TEST(a[0] == -b[0]);
    BOOST_TEST(a[1] == -b[1]);
    // (pointing to the own piece: west for the first, east for the second)
    BOOST_TEST(a[0] < 0.f);
}

BOOST_AUTO_TEST_CASE(BendsAreRoundedWithinTheLimit)
{
    // Turns on the node grid: east then south east (45 degrees), south east then south west (90), east then south west
    // (135), in both directions of the pieces
    const std::array<std::array<float, 2>, 3> node = {{{{100.f, 100.f}}, {{100.f, 100.f}}, {{100.f, 100.f}}}};
    const std::array<std::array<float, 4>, 3> legs = {
      {{{44.f, 100.f, 128.f, 128.f}}, {{72.f, 72.f, 72.f, 128.f}}, {{44.f, 100.f, 72.f, 128.f}}}};
    for(unsigned round = 0; round <= sr::MAX_ROUND; round++)
    {
        const float limit = sr::getMaxDeviation(round);
        float largest = 0.f;
        for(unsigned k = 0; k < legs.size(); k++)
        {
            for(const bool reversed : {false, true})
            {
                const auto& n = node[k];
                std::vector<sr::Segment> segs = {seg(legs[k][0], legs[k][1], n[0], n[1]),
                                                 seg(n[0], n[1], legs[k][2], legs[k][3])};
                if(reversed)
                    segs = {seg(n[0], n[1], legs[k][0], legs[k][1]), seg(legs[k][2], legs[k][3], n[0], n[1])};
                const auto [quads, st] = sr::buildQuads(segs, {}, limit, 6.f);
                BOOST_TEST_REQUIRE(quads.size() == 8u);
                BOOST_TEST(st.bends == 1u);
                BOOST_TEST(st.rounded == (round > 0 ? 1u : 0u));
                BOOST_TEST(st.maxDeviation <= limit + 1e-4f);
                largest = std::max(largest, st.maxDeviation);
                const unsigned e0 = reversed ? 0 : 1, e1 = reversed ? 1 : 0;
                const auto end0 = endOf(quads, 0, e0), end1 = endOf(quads, 1, e1);
                BOOST_TEST(end0[3] == (round > 0 ? sr::END_ARC : sr::END_SPLIT));
                // The same arc for both pieces, exactly opposite split normals
                BOOST_TEST(end0 == end1);
                const auto s0 = splitOf(quads, 0, e0), s1 = splitOf(quads, 1, e1);
                BOOST_TEST(s0[0] == -s1[0]);
                BOOST_TEST(s0[1] == -s1[1]);
                if(round > 0)
                {
                    // The arc touches both pieces: its center is its radius away from both lines
                    for(const auto& s : segs)
                    {
                        const float dx = s.to[0] - s.from[0], dy = s.to[1] - s.from[1];
                        const float len = std::sqrt(dx * dx + dy * dy);
                        const float dist = std::abs((end0[0] - s.from[0]) * dy - (end0[1] - s.from[1]) * dx) / len;
                        BOOST_TEST(std::abs(dist - end0[2]) < 1e-3f);
                    }
                }
            }
        }
        // The sharpest bend reaches the limit
        if(round > 0)
            BOOST_TEST(largest > 0.9f * limit);
    }
}

BOOST_AUTO_TEST_CASE(FlagsAndJunctionsKeepTheNode)
{
    // A bend on a flag: not rounded, not split (the road stays on the flag with round caps)
    const std::vector<sr::Segment> bend = {seg(44, 100, 100, 100), seg(100, 100, 128, 128)};
    sr::Quads built = sr::buildQuads(bend, {{{100.f, 100.f}}}, sr::getMaxDeviation(2), 6.f);
    BOOST_TEST(built.stats.bends == 0u);
    BOOST_TEST(endOf(built.vertices, 0, 1)[3] == sr::END_CAP);
    BOOST_TEST(endOf(built.vertices, 1, 0)[3] == sr::END_CAP);
    // Three pieces at a node (only at flags in the game, but also without the flag given): caps
    const std::vector<sr::Segment> junction = {seg(44, 100, 100, 100), seg(100, 100, 128, 128), seg(100, 100, 72, 128)};
    built = sr::buildQuads(junction, {}, sr::getMaxDeviation(1), 6.f);
    BOOST_TEST(built.stats.bends == 0u);
    for(unsigned i = 0; i < 3; i++)
        BOOST_TEST(endOf(built.vertices, i, i == 0 ? 1 : 0)[3] == sr::END_CAP);
}

BOOST_AUTO_TEST_CASE(QuadsCoverThePiece)
{
    const float half = 6.f;
    const std::vector<sr::Segment> segs = {seg(10, 20, 66, 20), seg(66, 20, 94, 48), seg(5, 5, 5, 5)};
    const auto quads = sr::buildQuads(segs, {}, sr::getMaxDeviation(1), half).vertices;
    // (the empty piece is left out)
    BOOST_TEST_REQUIRE(quads.size() == 8u);
    // First piece: from half before the first node to half after the second, across by at least half
    BOOST_TEST(quads[0].x == 10.f - half);
    BOOST_TEST(quads[2].x == 66.f + half);
    BOOST_TEST(std::abs(quads[1].y - quads[0].y) >= 2.f * half);
    // Nodes in all corners, shading linear along the piece (continued beyond the nodes)
    for(unsigned k = 0; k < 4; k++)
        BOOST_TEST(quads[k].nodes == (std::array<float, 4>{{10.f, 20.f, 66.f, 20.f}}));
    const float slope = (1.f - 0.8f) / 56.f;
    BOOST_TEST(std::abs(quads[0].r - (0.8f - slope * half)) < 1e-5f);
    BOOST_TEST(std::abs(quads[2].r - (1.f + slope * half)) < 1e-5f);
}

BOOST_AUTO_TEST_CASE(GlslSources)
{
    const glslTest::Interface vs = glslTest::parse(sr::getVertexShader()),
                              fs = glslTest::parse(sr::getFragmentShader());
    BOOST_TEST(vs.version == glslTest::MOD_VERSION);
    BOOST_TEST(fs.version == glslTest::MOD_VERSION);
    BOOST_TEST(glslTest::getLinkErrors(vs, fs).empty(), boost::test_tools::per_element());
    // The road from the world position (noise layers of the ground), its width at the zoom and the look of the style
    BOOST_TEST(fs.getUniformNames()
                 == (std::set<std::string>{"uBase", "uDark", "uDetail", "uDry", "uEarthGain", "uFringe", "uGroundY",
                                           "uHalfWidth", "uHoles", "uLight", "uMid", "uPeriod", "uPxPerWorld", "uRot",
                                           "uShadeScale", "uStyle", "uWild"}),
               boost::test_tools::per_element());
    BOOST_TEST(fs.uniforms.at("uBase") == fs.uniforms.at("uRot"));
    // The fragment shader includes the world noise it calls
    const glslTest::Interface noise = glslTest::parse(graphicsMod::worldNoise::getGlsl());
    BOOST_TEST(fs.uses("worldNoise"));
    BOOST_TEST(glslTest::getMissingFunctions(fs, noise).empty(), boost::test_tools::per_element());
}

BOOST_AUTO_TEST_SUITE_END()
