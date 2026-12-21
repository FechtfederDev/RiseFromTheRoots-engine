// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlslInterface.h"
#include "graphicsMod/TerrainLavaGround.h"
#include <boost/test/unit_test.hpp>
#include <vector>

namespace tlg = graphicsMod::terrainLavaGround;

BOOST_AUTO_TEST_SUITE(TerrainLavaGroundSuite)

BOOST_AUTO_TEST_CASE(Switch)
{
    // Level 0 is the look without it: default off, parameters neutral, tone of the stones 1
    tlg::setLevel(tlg::DEFAULT_LEVEL);
    BOOST_TEST(tlg::DEFAULT_LEVEL == 0u);
    BOOST_TEST(!tlg::isOn());
    const tlg::Params p0 = tlg::getParams(0);
    BOOST_TEST(p0.darken == 1.f);
    BOOST_TEST(p0.contrast == 0.f);
    BOOST_TEST(p0.relief == 0.f);
    BOOST_TEST(p0.scorch == 1.f);
    for(const float f : tlg::getStoneTone(0))
        BOOST_TEST(f == 1.f);
    tlg::setLevel(9);
    BOOST_TEST(tlg::getLevel() == tlg::MAX_LEVEL);
    BOOST_TEST(tlg::isOn());
    tlg::setLevel(0);
}

BOOST_AUTO_TEST_CASE(LevelsGetStronger)
{
    const tlg::Params p1 = tlg::getParams(1), p2 = tlg::getParams(2), p3 = tlg::getParams(3);
    BOOST_TEST(p1.darken < 1.f);
    BOOST_TEST(p2.darken < p1.darken);
    BOOST_TEST(p3.darken < p2.darken);
    BOOST_TEST(p2.contrast > p1.contrast);
    BOOST_TEST(p3.contrast > p2.contrast);
    BOOST_TEST(p2.relief > p1.relief);
    BOOST_TEST(p3.relief > p2.relief);
    BOOST_TEST(p2.scorch < p1.scorch);
    BOOST_TEST(p3.scorch < p2.scorch);
    // The cobbles of the lava with stones get the tone of the ground at the lava
    const auto tone = tlg::getStoneTone(2);
    BOOST_TEST(tone[0] == p2.darken * p2.scorch * tlg::SCORCH_TINT[0]);
    BOOST_TEST(tone[2] < tone[0]);
    BOOST_TEST(tlg::getParams(7).darken == p3.darken);
}

BOOST_AUTO_TEST_CASE(OnlyTheAlpinePastureOfTheWasteland)
{
    BOOST_TEST(tlg::isGroundTerrain(false, 1, 0x12));
    // (not the other ground of the wasteland, not the winter, not the greenland)
    for(const unsigned id : {0x00u, 0x04u, 0x07u, 0x08u, 0x0Eu, 0x0Fu, 0x01u, 0x03u})
        BOOST_TEST(!tlg::isGroundTerrain(false, 1, static_cast<uint8_t>(id)));
    BOOST_TEST(!tlg::isGroundTerrain(true, 1, 0x12));
    BOOST_TEST(!tlg::isGroundTerrain(false, 0, 0x12));
}

BOOST_AUTO_TEST_CASE(NearFieldReachIsAParameter)
{
    // The same lava node over a reach of 6 steps: 1 - steps / 6 (one step 213, three steps 128, 6 steps 0)
    const unsigned w = 16, h = 16;
    std::vector<bool> lava(w * h, false);
    lava[8 * w + 8] = true;
    const auto field = tlg::makeNearField(w, h, lava, 6.f);
    BOOST_TEST(field[8 * w + 8] == 255);
    BOOST_TEST(field[8 * w + 9] == 213);
    BOOST_TEST(field[8 * w + 11] == 128);
    BOOST_TEST(field[8 * w + 14] == 0);
    // Without the parameter: the reach of the cobble ground
    BOOST_TEST(tlg::makeNearField(w, h, lava) == tlg::makeNearField(w, h, lava, tlg::REACH_NODES));
}

BOOST_AUTO_TEST_CASE(NearFieldByStepsOverTheNeighbours)
{
    // 8 x 8 nodes, one node next to lava: 255 there, 1 - steps / REACH further away, 0 from REACH_NODES steps
    const unsigned w = 8, h = 8;
    std::vector<bool> lava(w * h, false);
    lava[3 * w + 3] = true;
    const auto field = tlg::makeNearField(w, h, lava);
    BOOST_TEST(field.size() == static_cast<size_t>(w * h));
    BOOST_TEST(field[3 * w + 3] == 255);
    // (neighbours of an odd row: x and x + 1 above and below, x - 1 and x + 1 in the row)
    for(const unsigned i : {3u * w + 2u, 3u * w + 4u, 2u * w + 3u, 2u * w + 4u, 4u * w + 3u, 4u * w + 4u})
        BOOST_TEST(field[i] == 170);
    // (a node three steps away is not scorched any more)
    BOOST_TEST(field[3 * w + 6] == 0);
    // No lava: nothing
    const auto none = tlg::makeNearField(w, h, std::vector<bool>(w * h, false));
    for(const auto v : none)
        BOOST_TEST(v == 0);
    // The map wraps around
    std::vector<bool> edge(w * h, false);
    edge[0] = true;
    const auto wrapped = tlg::makeNearField(w, h, edge);
    BOOST_TEST(wrapped[w - 1] == 170);
    BOOST_TEST(wrapped[(h - 1) * w] > 0);
    // A wrong size gives an empty (all 0) field
    for(const auto v : tlg::makeNearField(w, h, std::vector<bool>(3, true)))
        BOOST_TEST(v == 0);
}

BOOST_AUTO_TEST_CASE(GlslIsPartOfTheTerrainShader)
{
    // (docked into the terrain program: TerrainSurfaceSuite/FeaturesArePartOfTheTerrainProgram)
    const glslTest::Interface glsl = glslTest::parse(tlg::getGlsl());
    BOOST_TEST(glsl.functions.count("terrainLavaGround") == 1u);
    BOOST_TEST((glsl.uniforms.at("uLavaGround") == glslTest::Variable{"float"}));
}

BOOST_AUTO_TEST_SUITE_END()
