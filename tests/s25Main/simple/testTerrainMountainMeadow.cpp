// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlslInterface.h"
#include "graphicsMod/TerrainMountainMeadow.h"
#include "graphicsMod/frame/FrameContext.h"
#include <boost/test/unit_test.hpp>
#include <cmath>
#include <set>
#include <string>
#include <vector>

namespace tmm = graphicsMod::terrainMountainMeadow;

BOOST_AUTO_TEST_SUITE(TerrainMountainMeadowSuite)

BOOST_AUTO_TEST_CASE(Switch)
{
    // Level 0 is the look as before: default off, the original texture only
    tmm::setLevel(tmm::DEFAULT_LEVEL);
    BOOST_TEST(tmm::DEFAULT_LEVEL == 0u);
    BOOST_TEST(!tmm::isOn());
    const tmm::Params p0 = tmm::getParams(0);
    BOOST_TEST(p0.relief == 0.f);
    BOOST_TEST(p0.moss == 0.f);
    BOOST_TEST(p0.source == 1.f);
    tmm::setLevel(9);
    BOOST_TEST(tmm::getLevel() == tmm::MAX_LEVEL);
    BOOST_TEST(tmm::isOn());
    tmm::setLevel(0);
}

BOOST_AUTO_TEST_CASE(SizeSwitch)
{
    // Size 0 is the look as before; 1 to 3 make the plates and patches smaller
    BOOST_TEST(tmm::DEFAULT_SIZE == 0u);
    tmm::setSizeLevel(0);
    BOOST_TEST(tmm::sizeFactor(0) == 1.f);
    BOOST_TEST(tmm::sizeFactor(1) < 1.f);
    BOOST_TEST(tmm::sizeFactor(2) < tmm::sizeFactor(1));
    BOOST_TEST(tmm::sizeFactor(3) < tmm::sizeFactor(2));
    BOOST_TEST(tmm::sizeFactor(3) > 0.2f);
    tmm::setSizeLevel(9);
    BOOST_TEST(tmm::getSizeLevel() == tmm::MAX_SIZE);
    tmm::setSizeLevel(0);
    // Level 0 of the size: the texture as with the default argument; the others differ but keep the means and tile
    const unsigned size = 128;
    const auto base = tmm::makeTexture(size);
    BOOST_TEST(tmm::makeTexture(size, 0)[0] == base[0]);
    for(unsigned s = 1; s <= tmm::MAX_SIZE; s++)
    {
        const auto levels = tmm::makeTexture(size, s);
        BOOST_TEST_REQUIRE(levels.size() == base.size());
        BOOST_TEST(levels[0] != base[0]);
        double relief = 0.;
        for(size_t i = 1; i < levels[0].size(); i += 4)
            relief += levels[0][i];
        BOOST_TEST(std::abs(relief / (static_cast<double>(size) * size) - 127.5) < 3.);
    }
}

BOOST_AUTO_TEST_CASE(LevelsGetStronger)
{
    const tmm::Params p1 = tmm::getParams(1), p2 = tmm::getParams(2), p3 = tmm::getParams(3);
    BOOST_TEST(p1.relief > 0.f);
    BOOST_TEST(p2.relief > p1.relief);
    BOOST_TEST(p3.relief > p2.relief);
    BOOST_TEST(p2.moss > p1.moss);
    BOOST_TEST(p3.moss > p2.moss);
    BOOST_TEST(p1.source < 1.f);
    BOOST_TEST(p2.source < p1.source);
    BOOST_TEST(p3.source <= p2.source);
    BOOST_TEST(tmm::getParams(7).relief == p3.relief);
}

BOOST_AUTO_TEST_CASE(OnlyTheMountainMeadowOfTheGreenland)
{
    BOOST_TEST(tmm::isMeadowTerrain(false, 0, 0x12));
    // (not the meadows and mountains of the greenland, not the wasteland (its cobbles), not the winter)
    for(const unsigned id : {0x01u, 0x08u, 0x09u, 0x0Au, 0x0Bu, 0x0Eu, 0x0Fu, 0x22u})
        BOOST_TEST(!tmm::isMeadowTerrain(false, 0, static_cast<uint8_t>(id)));
    BOOST_TEST(!tmm::isMeadowTerrain(false, 1, 0x12));
    BOOST_TEST(!tmm::isMeadowTerrain(true, 2, 0x12));
    BOOST_TEST(!tmm::isMeadowTerrain(true, 0, 0x12));
}

BOOST_AUTO_TEST_CASE(PaletteFromTheMaterialsOfTheTexture)
{
    // Two grass, one warm and one cool rock texel, one transparent texel (skipped)
    const std::vector<uint8_t> rgba = {91, 135, 19,  255, 103, 147, 23, 255, 159, 131,
                                       91, 255, 119, 127, 135, 255, 0,  255, 0,   0};
    const auto p = tmm::makePalette(rgba);
    BOOST_TEST_REQUIRE(p.has_value());
    BOOST_TEST(p->grassShare == 0.5f);
    BOOST_TEST(p->coolShare == 0.5f);
    BOOST_TEST(std::abs(p->grass[0] - 97.f / 255.f) < 1e-5f);
    BOOST_TEST(std::abs(p->warm[2] - 91.f / 255.f) < 1e-5f);
    BOOST_TEST(std::abs(p->cool[2] - 135.f / 255.f) < 1e-5f);
    // A material without texels takes the mean of all; nothing at all: no palette
    const auto onlyGrass = tmm::makePalette({91, 135, 19, 255});
    BOOST_TEST_REQUIRE(onlyGrass.has_value());
    BOOST_TEST(onlyGrass->warm[1] == onlyGrass->grass[1]);
    BOOST_TEST(onlyGrass->coolShare == 0.f);
    BOOST_TEST(!tmm::makePalette({}).has_value());
    BOOST_TEST(!tmm::makePalette({1, 2, 3, 0}).has_value());
}

BOOST_AUTO_TEST_CASE(TextureTilesAndKeepsItsMeans)
{
    const unsigned size = 128;
    const auto levels = tmm::makeTexture(size);
    BOOST_TEST_REQUIRE(levels.size() == 8u);
    BOOST_TEST(levels[0].size() == static_cast<size_t>(size) * size * 4u);
    // Relief with the mean 0.5 (the brightness of the rock stays), priority and noise equalized (mean 0.5, the
    // whole range)
    std::array<double, 4> sum{};
    std::array<int, 4> lo{{255, 255, 255, 255}}, hi{};
    for(size_t i = 0; i < levels[0].size(); i += 4)
    {
        for(unsigned k = 0; k < 4; k++)
        {
            sum[k] += levels[0][i + k];
            lo[k] = std::min<int>(lo[k], levels[0][i + k]);
            hi[k] = std::max<int>(hi[k], levels[0][i + k]);
        }
    }
    const double n = static_cast<double>(size) * size;
    for(unsigned k = 1; k < 4; k++)
        BOOST_TEST(std::abs(sum[k] / n - 127.5) < 3.);
    for(unsigned k = 2; k < 4; k++)
    {
        BOOST_TEST(lo[k] == 0);
        BOOST_TEST(hi[k] == 255);
    }
    // Tileable: the first and the last column (and row) differ no more than neighbouring columns inside
    const auto at = [&](unsigned x, unsigned y, unsigned k) {
        return static_cast<int>(levels[0][(static_cast<size_t>(y) * size + x) * 4 + k]);
    };
    for(unsigned k = 2; k < 4; k++)
    {
        double wrap = 0., inside = 0.;
        for(unsigned y = 0; y < size; y++)
        {
            wrap += std::abs(at(size - 1, y, k) - at(0, y, k));
            inside += std::abs(at(size / 2, y, k) - at(size / 2 + 1, y, k));
        }
        BOOST_TEST(wrap < 3. * inside + 64.);
    }
    // The same texture on every call
    BOOST_TEST(tmm::makeTexture(size)[2] == levels[2]);
}

BOOST_AUTO_TEST_CASE(UvRepeatsWithTheMap)
{
    // Whole repeats over one period of the map: the uv moves by integers after one period
    const std::array<float, 2> period = {{56.f * 64.f, 28.f * 64.f * graphicsMod::frame::GROUND_Y_SCALE}};
    for(unsigned lookup = 0; lookup < 2; lookup++)
    {
        const auto m = tmm::getUv(lookup, period);
        for(unsigned i = 0; i < 4; i++)
        {
            const float v = m[i] * period[i % 2];
            BOOST_TEST(std::abs(v - std::round(v)) < 1e-3f);
        }
    }
    // The fine lookup: about TEXEL_PX ground pixels per texel along x
    const auto m = tmm::getUv(0, period);
    const float texelsPerPx = std::hypot(m[0], m[2]) * static_cast<float>(tmm::TEXTURE_SIZE);
    BOOST_TEST(std::abs(texelsPerPx * tmm::TEXEL_PX - 1.f) < 0.15f);
}

BOOST_AUTO_TEST_CASE(GlslIsPartOfTheTerrainShader)
{
    // (docked into the terrain program: TerrainSurfaceSuite/FeaturesArePartOfTheTerrainProgram)
    const glslTest::Interface glsl = glslTest::parse(tmm::getGlsl());
    BOOST_TEST((glsl.functions == std::set<std::string>{"terrainMountainMeadow"}));
    BOOST_TEST((glsl.uniforms.at("uMeadowOn") == glslTest::Variable{"float"}));
}

BOOST_AUTO_TEST_SUITE_END()
