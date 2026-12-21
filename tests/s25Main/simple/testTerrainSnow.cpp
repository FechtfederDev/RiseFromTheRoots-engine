// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlslInterface.h"
#include "graphicsMod/TerrainSnow.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <string>
#include <vector>

namespace snw = graphicsMod::terrainSnow;

BOOST_AUTO_TEST_SUITE(TerrainSnowSuite)

BOOST_AUTO_TEST_CASE(Switch)
{
    snw::setLevel(snw::DEFAULT_LEVEL);
    snw::setLevel(0);
    BOOST_TEST(!snw::isOn());
    snw::setLevel(9);
    BOOST_TEST(snw::getLevel() == snw::MAX_LEVEL);
    BOOST_TEST(snw::isOn());
    snw::setLevel(snw::DEFAULT_LEVEL);
}

BOOST_AUTO_TEST_CASE(LevelsGetStronger)
{
    // Level 1 only blends softly and takes the dithering out, no material; the next levels add it and grow
    const snw::Params p1 = snw::getParams(1), p2 = snw::getParams(2), p3 = snw::getParams(3);
    BOOST_TEST(p1.grain == 0.f);
    BOOST_TEST(p1.drift == 0.f);
    BOOST_TEST(p2.grain > 0.f);
    BOOST_TEST(p2.drift > 0.f);
    BOOST_TEST(p3.grain > p2.grain);
    BOOST_TEST(p3.drift > p2.drift);
    BOOST_TEST(p3.hollow > p2.hollow);
    for(const auto& p : {p1, p2, p3})
    {
        BOOST_TEST(p.source >= 0.f);
        BOOST_TEST(p.source <= 0.5f);
        BOOST_TEST(p.light >= 0.f);
        BOOST_TEST(p.light <= 1.f);
        // (a wider border than the other terrains)
        BOOST_TEST(p.softness > 1.f);
    }
    // Out of range levels are clamped
    BOOST_TEST(snw::getParams(0).grain == p1.grain);
    BOOST_TEST(snw::getParams(7).grain == p3.grain);
}

BOOST_AUTO_TEST_CASE(Glsl)
{
    // A function of the terrain program, switched by a uniform (TerrainSurfaceSuite/FeaturesArePartOfTheTerrainProgram)
    const glslTest::Interface glsl = glslTest::parse(snw::getGlsl());
    BOOST_TEST((glsl.functions == std::set<std::string>{"terrainSnow"}));
    BOOST_TEST((glsl.uniforms.at("uSnowOn") == glslTest::Variable{"float"}));
    // (the noise comes from the texture: no computed noise in the look)
    BOOST_TEST((glsl.uniforms.at("uSnowNoise") == glslTest::Variable{"sampler2D"}));
    BOOST_TEST(!glsl.uses("lnoise"));
}

BOOST_AUTO_TEST_CASE(NoiseTexture)
{
    constexpr unsigned n = 256;
    const auto levels = snw::makeNoiseTexture(n);
    BOOST_TEST_REQUIRE(levels.size() == 9u);
    BOOST_TEST(levels[0].size() == n * n * 4u);
    BOOST_TEST(levels.back().size() == 4u);
    std::array<double, 4> sum{};
    std::array<int, 4> lo{{255, 255, 255, 255}}, hi{};
    for(unsigned i = 0; i < n * n; i++)
        for(unsigned k = 0; k < 4; k++)
        {
            const int v = levels[0][i * 4 + k];
            sum[k] += v;
            lo[k] = std::min(lo[k], v);
            hi[k] = std::max(hi[k], v);
        }
    for(unsigned k = 0; k < 4; k++)
    {
        BOOST_TEST(std::abs(sum[k] / (n * n) / 255. - 0.5) < 0.12);
        BOOST_TEST(hi[k] - lo[k] > 60);
    }
    // Tileable: the last column continues into the first as smoothly as neighbouring columns do (value noises, r)
    double seam = 0, inner = 0;
    for(unsigned y = 0; y < n; y++)
    {
        seam += std::abs(levels[0][(y * n + n - 1) * 4] - levels[0][(y * n) * 4]);
        inner += std::abs(levels[0][(y * n + n / 2) * 4] - levels[0][(y * n + n / 2 + 1) * 4]);
    }
    BOOST_TEST(seam < 3 * inner + 2 * n);
    // The grain (b) averages away in the mipmaps: the smallest level is flat, level 0 is not
    BOOST_TEST(std::abs(levels.back()[2] - 128) < 40);
    // The same texture every time
    BOOST_TEST((snw::makeNoiseTexture(n)[0] == levels[0]));
}

BOOST_AUTO_TEST_CASE(NoiseUvRepeatsOverTheMap)
{
    const std::array<float, 2> period = {{64.f * 96.f, 32.f * 64.f * 0.75f}};
    const auto m = snw::getNoiseUv(period);
    for(const auto& v : {std::array<float, 2>{{m[0] * period[0], m[2] * period[0]}},
                         std::array<float, 2>{{m[1] * period[1], m[3] * period[1]}}})
        for(const float c : v)
            BOOST_TEST(std::abs(c - std::round(c)) < 1e-3f);
    // About one texel per ground pixel
    const float texels = std::hypot(m[0], m[2]) * snw::NOISE_TEXTURE_SIZE;
    BOOST_TEST(texels > 0.6f);
    BOOST_TEST(texels < 1.5f);
}

BOOST_AUTO_TEST_SUITE_END()
