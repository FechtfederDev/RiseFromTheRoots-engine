// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlslInterface.h"
#include "graphicsMod/GroundDecoration.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/WorldNoise.h"
#include "graphicsMod/frame/FrameContext.h"
#include <boost/test/unit_test.hpp>
#include <array>
#include <cmath>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace gd = graphicsMod::groundDecoration;

BOOST_AUTO_TEST_SUITE(GroundDecorationSuite)

BOOST_AUTO_TEST_CASE(ProfilesByLandscape)
{
    // Meadows have grass and flowers, the meadow with flowers the most flowers
    const auto meadow = gd::getProfile(gd::Landscape::Greenland, 0x08);
    const auto flowers = gd::getProfile(gd::Landscape::Greenland, 0x0F);
    BOOST_TEST_REQUIRE(meadow.has_value());
    BOOST_TEST_REQUIRE(flowers.has_value());
    BOOST_TEST(meadow->grass > 0.5f);
    BOOST_TEST(flowers->flowers > meadow->flowers);
    BOOST_TEST(meadow->cracks == 0.f);
    // Dry wasteland: cracks, little grass, no stones on the sand
    const auto waste = gd::getProfile(gd::Landscape::Wasteland, 0x04);
    BOOST_TEST_REQUIRE(waste.has_value());
    BOOST_TEST(waste->cracks > 0.f);
    BOOST_TEST(waste->stones == 0.f);
    BOOST_TEST(waste->dry == 1.f);
    // No stones on the meadows, the savannah, the steppe and the beach of the greenland; the scree of
    // the flat mountain and the dark stones of the wasteland stay
    for(const unsigned s2Id : {0x08u, 0x09u, 0x0Au, 0x0Fu, 0x00u, 0x0Eu, 0x12u, 0x04u})
        BOOST_TEST(gd::getProfile(gd::Landscape::Greenland, s2Id)->stones == 0.f, s2Id);
    BOOST_TEST(gd::getProfile(gd::Landscape::Greenland, 0x22)->stones > 0.f);
    BOOST_TEST(gd::getProfile(gd::Landscape::Wasteland, 0x0E)->stones > 0.f);
    // No decoration on water, lava, swamp, snow, mountains and in the winter world
    for(const unsigned s2Id : {0x01u, 0x02u, 0x03u, 0x05u, 0x06u, 0x0Bu, 0x10u, 0x13u})
        BOOST_TEST(!gd::getProfile(gd::Landscape::Greenland, s2Id).has_value(), s2Id);
    for(const unsigned s2Id : {0x00u, 0x08u, 0x0Fu})
        BOOST_TEST(!gd::getProfile(gd::Landscape::Winter, s2Id).has_value(), s2Id);
    // All values in their ranges
    for(const auto landscape : {gd::Landscape::Greenland, gd::Landscape::Wasteland})
    {
        for(unsigned s2Id = 0; s2Id < 0x30; s2Id++)
        {
            const auto p = gd::getProfile(landscape, s2Id);
            if(!p)
                continue;
            for(const float v : {p->grass, p->stones, p->cracks, p->dust, p->dry, p->flowers})
                BOOST_TEST((v >= 0.f && v <= 1.f));
            BOOST_TEST((p->height > 0.f && p->height <= 1.2f));
            BOOST_TEST((p->size > 0.f && p->size <= 1.5f));
        }
    }
}

BOOST_AUTO_TEST_CASE(NodeProfileFadesTowardsOtherTerrain)
{
    const gd::Profile meadow = *gd::getProfile(gd::Landscape::Greenland, 0x08);
    const gd::Profile steppe = *gd::getProfile(gd::Landscape::Greenland, 0x0E);
    std::array<std::optional<gd::Profile>, 6> all;
    all.fill(meadow);
    const auto full = gd::getNodeProfile(all);
    BOOST_TEST(full[0] == meadow.grass, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(full[1] == meadow.stones, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(full[4] == meadow.height, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(full[6] == meadow.flowers, boost::test_tools::tolerance(1e-6f));
    // Half of the triangles without decoration (water): densities fade (share squared), the look stays
    std::array<std::optional<gd::Profile>, 6> half = {
      {meadow, meadow, meadow, std::nullopt, std::nullopt, std::nullopt}};
    const auto h = gd::getNodeProfile(half);
    BOOST_TEST(h[0] == meadow.grass * 0.25f, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(h[1] == meadow.stones * 0.25f, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(h[4] == meadow.height, boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(h[5] == meadow.dry, boost::test_tools::tolerance(1e-6f));
    // Two terrains: the mean
    std::array<std::optional<gd::Profile>, 6> mixed = {{meadow, meadow, meadow, steppe, steppe, steppe}};
    const auto m = gd::getNodeProfile(mixed);
    BOOST_TEST(m[0] == 0.5f * (meadow.grass + steppe.grass), boost::test_tools::tolerance(1e-6f));
    BOOST_TEST(m[5] == 0.5f * (meadow.dry + steppe.dry), boost::test_tools::tolerance(1e-6f));
    // None: nothing
    const auto none = gd::getNodeProfile({});
    for(const float v : none)
        BOOST_TEST(v == 0.f);
}

BOOST_AUTO_TEST_CASE(PatchesKeepTheMean)
{
    // The patches vary the density of the grass and the flowers per node, the mean stays about the same
    double grass = 0, flowers = 0, lo = 1, hi = 0;
    const unsigned n = 128;
    for(unsigned y = 0; y < n; y++)
    {
        for(unsigned x = 0; x < n; x++)
        {
            std::array<float, gd::PROFILE_FLOATS> p = {{0.5f, 0.1f, 0.f, 0.f, 1.f, 0.f, 0.2f, 1.f}};
            gd::addPatches(p, x, y);
            grass += p[0];
            flowers += p[6];
            lo = std::min(lo, double(p[0]));
            hi = std::max(hi, double(p[0]));
            // (the other values stay)
            BOOST_TEST(p[1] == 0.1f);
            BOOST_TEST(p[4] == 1.f);
        }
    }
    BOOST_TEST(grass / (n * n) == 0.5, boost::test_tools::tolerance(0.02));
    BOOST_TEST(flowers / (n * n) == 0.2, boost::test_tools::tolerance(0.02));
    BOOST_TEST(lo < 0.3);
    BOOST_TEST(hi > 0.7);
}

BOOST_AUTO_TEST_CASE(RandomValuesAreFixedAndSpread)
{
    // Same node, same value (every frame, every session); values in [0, 1), different salts independent
    BOOST_TEST(gd::getNodeRandom(12, 34, 1) == gd::getNodeRandom(12, 34, 1));
    BOOST_TEST(gd::getNodeRandom(12, 34, 1) != gd::getNodeRandom(12, 34, 2));
    BOOST_TEST(gd::getNodeRandom(12, 34, 1) != gd::getNodeRandom(34, 12, 1));
    std::array<unsigned, 10> histogram{};
    for(unsigned y = 0; y < 100; y++)
    {
        for(unsigned x = 0; x < 100; x++)
        {
            const float v = gd::getCellRandom(gd::Lattice::Grass, x, y, 3);
            BOOST_TEST_REQUIRE((v >= 0.f && v < 1.f));
            histogram[static_cast<unsigned>(v * 10.f)]++;
        }
    }
    for(const unsigned count : histogram)
        BOOST_TEST((count > 850u && count < 1150u), count);
    // The lattices use different values
    BOOST_TEST(gd::getCellRandom(gd::Lattice::Grass, 3, 4, 0) != gd::getCellRandom(gd::Lattice::Stones, 3, 4, 0));
}

BOOST_AUTO_TEST_CASE(CellsWrapWithTheMap)
{
    // A whole number of cells across the map, each close to the wanted size
    for(const std::array<float, 2> period :
        {std::array<float, 2>{{56.f * 64, 28.f * 64}}, std::array<float, 2>{{56.f * 256, 28.f * 256}},
         std::array<float, 2>{{56.f * 38, 28.f * 97}}})
    {
        for(const auto& cellPx : {gd::GRASS_CELL_PX, gd::STONE_CELL_PX, gd::CRACK_CELL_PX})
        {
            const auto n = gd::getCellCount(cellPx, period);
            for(unsigned i = 0; i < 2; i++)
            {
                BOOST_TEST(n[i] == std::round(n[i]));
                BOOST_TEST(period[i] / n[i] == cellPx[i], boost::test_tools::tolerance(0.08f));
            }
        }
    }
    // The shader relies on these: tufts reach at most half a cell to the sides and less than a cell up
    BOOST_TEST(gd::GRASS_CELL_PX[0] >= 7.8f);
    BOOST_TEST(gd::GRASS_CELL_PX[1] >= 10.f);
}

BOOST_AUTO_TEST_CASE(WindPhaseInRange)
{
    for(const double t : {0., 1.5, 3.1, 1234.567, 1e7 + 0.3})
    {
        const float ph = gd::getPhase(t, gd::WIND_PERIOD_S);
        BOOST_TEST((ph >= 0.f && ph < 6.2832f));
    }
    BOOST_TEST(gd::getPhase(gd::WIND_PERIOD_S * 1000, gd::WIND_PERIOD_S) == 0.f, boost::test_tools::tolerance(1e-3f));
    // (small steps stay small after a long game: double precision)
    const float a = gd::getPhase(1e6, gd::WIND_PERIOD_S), b = gd::getPhase(1e6 + 0.05, gd::WIND_PERIOD_S);
    const float expected = static_cast<float>(0.05 / gd::WIND_PERIOD_S * 6.283185307179586);
    BOOST_TEST(std::fmod(b - a + 6.2831853f, 6.2831853f) == expected, boost::test_tools::tolerance(1e-2f));
}

BOOST_AUTO_TEST_CASE(SwitchesAndDensity)
{
    const gd::Info before = gd::getInfo();
    BOOST_TEST(before.enabled);
    BOOST_TEST(before.density == gd::DEFAULT_DENSITY);
    gd::setDensity(9);
    BOOST_TEST(gd::getDensity() == gd::MAX_DENSITY);
    gd::setDensity(gd::DEFAULT_DENSITY);
    BOOST_TEST(gd::getDensityFactor(0) < gd::getDensityFactor(1));
    BOOST_TEST(gd::getDensityFactor(1) < gd::getDensityFactor(2));
    BOOST_TEST(gd::getDensityFactor(1) == 1.f);
    gd::setWind(false);
    BOOST_TEST(!gd::getWind());
    gd::setWind(true);
    gd::setEnabled(false);
    // Switched off: never shown
    BOOST_TEST(!gd::isShown(graphicsMod::frame::current()));
    gd::setEnabled(true);
#ifdef RTTR_GROUND_DECORATION
    BOOST_TEST(gd::isAvailable());
#endif
    // Without a GL context nothing is drawn (and nothing fails)
    std::vector<gd::Vertex> vertices(3);
    gd::draw(graphicsMod::frame::current(), vertices, {0, 1, 2}, {{100.f, 100.f}}, 2.f, gd::Landscape::Greenland);
    BOOST_TEST(!gd::getInfo().failed);
}

BOOST_AUTO_TEST_CASE(BarePatchesFromWorldNoise)
{
    // Off (default): the sine patterns as before, the second desert of the greenland undecorated
    gd::setBare(0);
    BOOST_TEST(gd::getBareAmplitude(0) == 0.f);
    BOOST_TEST(!gd::getProfile(gd::Landscape::Greenland, 0x07).has_value());
    // The amplitude grows with the level, level 1 as far as the sine patterns, clamped above the maximum
    BOOST_TEST(gd::getBareAmplitude(1) == 0.3f);
    BOOST_TEST(gd::getBareAmplitude(1) < gd::getBareAmplitude(2));
    BOOST_TEST(gd::getBareAmplitude(2) < gd::getBareAmplitude(3));
    BOOST_TEST(gd::getBareAmplitude(9) == gd::getBareAmplitude(gd::MAX_BARE));
    gd::setBare(9);
    BOOST_TEST(gd::getBare() == gd::MAX_BARE);
    // On: the second desert decorated like the first, other terrains and landscapes unchanged
    const auto desert = gd::getProfile(gd::Landscape::Greenland, 0x04);
    const auto desert2 = gd::getProfile(gd::Landscape::Greenland, 0x07);
    BOOST_TEST_REQUIRE(desert.has_value());
    BOOST_TEST_REQUIRE(desert2.has_value());
    BOOST_TEST(desert2->grass == desert->grass);
    BOOST_TEST(desert2->stones == desert->stones);
    BOOST_TEST(desert2->dry == desert->dry);
    BOOST_TEST(desert2->size == desert->size);
    for(const unsigned s2Id : {0x01u, 0x02u, 0x03u, 0x05u, 0x06u, 0x0Bu, 0x10u, 0x13u})
        BOOST_TEST(!gd::getProfile(gd::Landscape::Greenland, s2Id).has_value(), s2Id);
    BOOST_TEST(!gd::getProfile(gd::Landscape::Winter, 0x07).has_value());
    gd::setBare(0);
    BOOST_TEST(!gd::getProfile(gd::Landscape::Greenland, 0x07).has_value());
}

BOOST_AUTO_TEST_CASE(SandWithoutProfileWithDecoSandOff)
{
    // Sand decorated by default; with deco_sand 0 the sand of the greenland and the wasteland has no profile, the
    // meadows, the steppe and the flat mountain keep theirs
    namespace reg = graphicsMod::reg;
    const reg::Entry* const sandEntry = reg::find("deco_sand");
    BOOST_TEST((!sandEntry || sandEntry->defaultValue == 1));
    const int prevSand = sandEntry ? reg::value(reg::keyOf(*sandEntry)) : 1;
    BOOST_TEST(gd::hasSandDecoration() == (prevSand != 0));
    const unsigned prevBare = gd::getBare();
    gd::setBare(1);
    const std::vector<int> levels = sandEntry ? std::vector<int>{1, 0} : std::vector<int>{1};
    for(const int sand : levels)
    {
        if(sandEntry)
            reg::set(reg::keyOf(*sandEntry), sand);
        BOOST_TEST(gd::hasSandDecoration() == (sand != 0));
        for(const unsigned s2Id : {0x04u, 0x07u})
        {
            BOOST_TEST(gd::getProfile(gd::Landscape::Greenland, s2Id).has_value() == (sand != 0), s2Id);
            BOOST_TEST(gd::getProfile(gd::Landscape::Wasteland, s2Id).has_value() == (sand != 0), s2Id);
        }
        for(const unsigned s2Id : {0x08u, 0x09u, 0x0Au, 0x0Fu, 0x00u, 0x0Eu, 0x12u, 0x22u})
            BOOST_TEST(gd::getProfile(gd::Landscape::Greenland, s2Id).has_value(), s2Id);
        BOOST_TEST(gd::getProfile(gd::Landscape::Wasteland, 0x08u).has_value());
        // A node at the beach: the grass of the meadow next to it stays, faded by the share of decorated triangles
        const gd::Profile meadow = *gd::getProfile(gd::Landscape::Greenland, 0x08);
        const std::optional<gd::Profile> beach = gd::getProfile(gd::Landscape::Greenland, 0x04);
        const auto node = gd::getNodeProfile({{meadow, meadow, meadow, beach, beach, beach}});
        BOOST_TEST(node[0] > 0.f);
        if(sand == 0)
            BOOST_TEST(node[0] == meadow.grass * 0.25f, boost::test_tools::tolerance(1e-5f));
    }
    gd::setBare(prevBare);
    if(sandEntry)
        reg::set(reg::keyOf(*sandEntry), prevSand);
}

BOOST_AUTO_TEST_CASE(VariationFieldIsSmoothFixedAndWraps)
{
    const unsigned w = 64, h = 48;
    // Same node, same values; the fields wrap with the map
    const auto a = gd::getVariationField(10, 20, w, h);
    BOOST_TEST(a == gd::getVariationField(10, 20, w, h));
    // (neighbours across the edge of the map differ no more than neighbours inside the map)
    std::array<float, gd::VARIATION_FLOATS> inside{}, across{};
    for(unsigned y = 0; y < h; y++)
    {
        for(unsigned x = 0; x < w; x++)
        {
            const auto f = gd::getVariationField(x, y, w, h);
            const auto n = gd::getVariationField((x + 1) % w, y, w, h);
            for(unsigned k = 0; k < gd::VARIATION_FLOATS; k++)
                (x + 1 < w ? inside : across)[k] = std::max((x + 1 < w ? inside : across)[k], std::abs(f[k] - n[k]));
        }
    }
    for(unsigned k = 0; k < gd::VARIATION_FLOATS; k++)
        BOOST_TEST(across[k] <= inside[k] + 1e-4f, k);
    // Large scale: neighbouring nodes are close, the field covers its range, bare patches are rare
    double diff = 0, lo = 1, hi = -1, bare = 0;
    for(unsigned y = 0; y < h; y++)
    {
        for(unsigned x = 0; x < w; x++)
        {
            const auto f = gd::getVariationField(x, y, w, h);
            const auto n = gd::getVariationField((x + 1) % w, y, w, h);
            diff += std::abs(f[0] - n[0]);
            lo = std::min(lo, double(f[0]));
            hi = std::max(hi, double(f[0]));
            for(unsigned k = 2; k < gd::VARIATION_FLOATS; k++)
                BOOST_TEST((f[k] >= 0.f && f[k] <= 1.f));
            std::array<float, gd::PROFILE_FLOATS> p = {{0.8f, 0.05f, 0.f, 0.f, 1.f, 0.f, 0.2f, 1.f}};
            bare += gd::applyVariation(p, f, gd::DEFAULT_VARIATION) > 0.5f ? 1 : 0;
        }
    }
    BOOST_TEST(diff / (w * h) < 0.25);
    BOOST_TEST(lo < -0.5);
    BOOST_TEST(hi > 0.5);
    BOOST_TEST(bare / (w * h) > 0.01);
    BOOST_TEST(bare / (w * h) < 0.15);
}

BOOST_AUTO_TEST_CASE(VariationMakesTussocksLawnAndBarePatches)
{
    const std::array<float, gd::PROFILE_FLOATS> meadow = {{0.8f, 0.05f, 0.f, 0.f, 1.f, 0.f, 0.2f, 1.f}};
    // Without variation nothing changes
    auto p = meadow;
    BOOST_TEST(gd::applyVariation(p, {{1.f, 1.f, 1.f, 1.f}}, 0) == 0.f);
    BOOST_TEST((p == meadow));
    // Long grass (tussocks) at least 1.5 times as high with the default, short lawn lower
    p = meadow;
    gd::applyVariation(p, {{1.f, 0.f, 0.f, 0.f}}, gd::DEFAULT_VARIATION);
    BOOST_TEST(p[4] >= 1.5f);
    p = meadow;
    gd::applyVariation(p, {{-1.f, 0.f, 0.f, 0.f}}, gd::DEFAULT_VARIATION);
    BOOST_TEST(p[4] < 0.8f);
    // Bare patch: little grass, no flowers
    p = meadow;
    const float bare = gd::applyVariation(p, {{0.f, 0.f, 1.f, 0.f}}, gd::DEFAULT_VARIATION);
    BOOST_TEST(bare == 1.f);
    BOOST_TEST(p[0] < 0.1f);
    BOOST_TEST(p[6] == 0.f);
    // Islands of flowers: many flowers inside, few outside
    auto in = meadow, out = meadow;
    gd::applyVariation(in, {{0.f, 0.f, 0.f, 1.f}}, gd::DEFAULT_VARIATION);
    gd::applyVariation(out, {{0.f, 0.f, 0.f, 0.f}}, gd::DEFAULT_VARIATION);
    BOOST_TEST(in[6] > 4.f * out[6]);
    // No decoration at the node (shore): no bare patch
    std::array<float, gd::PROFILE_FLOATS> none{};
    BOOST_TEST(gd::applyVariation(none, {{0.f, 0.f, 1.f, 0.f}}, gd::DEFAULT_VARIATION) == 0.f);
    // Stronger variation, stronger effect
    auto weak = meadow, strong = meadow;
    gd::applyVariation(weak, {{1.f, 0.f, 0.f, 0.f}}, 1);
    gd::applyVariation(strong, {{1.f, 0.f, 0.f, 0.f}}, 3);
    BOOST_TEST(weak[4] < strong[4]);
    gd::setVariation(9);
    BOOST_TEST(gd::getVariation() == gd::MAX_VARIATION);
    gd::setVariation(gd::DEFAULT_VARIATION);
}

BOOST_AUTO_TEST_CASE(SwitchPerLandscape)
{
    // Switch per landscape
    for(const auto l : {gd::Landscape::Greenland, gd::Landscape::Wasteland, gd::Landscape::Winter})
    {
        BOOST_TEST(gd::isLandscapeEnabled(l));
        gd::setLandscapeEnabled(l, false);
        BOOST_TEST(!gd::isLandscapeEnabled(l));
        gd::setLandscapeEnabled(l, true);
    }
}

BOOST_AUTO_TEST_CASE(WastelandLookOf0043IsTheDefault)
{
    // The default look has the full profile of the wasteland with fewer and fainter stones, cracks and dust.
    BOOST_TEST(gd::DEFAULT_WASTELAND_LOOK < gd::MAX_WASTELAND_LOOK);
    BOOST_TEST(gd::getWastelandLook() == gd::DEFAULT_WASTELAND_LOOK);
    gd::setWastelandLook(9);
    BOOST_TEST(gd::getWastelandLook() == gd::MAX_WASTELAND_LOOK);
    gd::setWastelandLook(gd::DEFAULT_WASTELAND_LOOK);
    // Weaker stage by stage, the last stage as the calm look
    float before = 0.f;
    for(unsigned look = 0; look <= gd::MAX_WASTELAND_LOOK; look++)
    {
        const auto calm = gd::getWastelandCalm(look);
        BOOST_TEST((calm[0] > 0.f && calm[0] <= 1.f && calm[1] > 0.f && calm[1] <= 1.f));
        BOOST_TEST(calm[0] * calm[1] > before);
        before = calm[0] * calm[1];
    }
    BOOST_TEST(before == 1.f);
    const auto calm = gd::getWastelandCalm(gd::DEFAULT_WASTELAND_LOOK);
    BOOST_TEST((calm[0] * calm[1] >= 0.3f && calm[0] * calm[1] <= 0.7f));
    // The full profile: cracks and dust on the sand, no dark stones there
    const auto sand = gd::getProfile(gd::Landscape::Wasteland, 0x04);
    BOOST_TEST_REQUIRE(sand.has_value());
    BOOST_TEST(sand->stones == 0.f);
    BOOST_TEST(sand->size == 1.4f);
    // Its own program with CALM defined (the greenland program does not change): the same text with one line more,
    // reading the calm of the look from its own uniform
    const std::string green = gd::getFragmentShader(), calmFs = gd::getCalmWastelandFragmentShader();
    BOOST_TEST(calmFs.size() == green.size() + std::string("#define CALM 1\n").size());
    const glslTest::Interface greenProgram = glslTest::parse(green), calmProgram = glslTest::parse(calmFs);
    BOOST_TEST(greenProgram.defines.count("CALM") == 0u);
    BOOST_TEST(calmProgram.defines.at("CALM") == "1");
    std::set<std::string> calmUniforms = greenProgram.getUniformNames();
    calmUniforms.insert("uCalm");
    BOOST_TEST(calmProgram.getUniformNames() == calmUniforms, boost::test_tools::per_element());
}

BOOST_AUTO_TEST_CASE(ShaderSourcesAreGlsl120)
{
    const glslTest::Interface vs = glslTest::parse(gd::getVertexShader()),
                              fs = glslTest::parse(gd::getFragmentShader());
    BOOST_TEST(vs.version == glslTest::MOD_VERSION);
    BOOST_TEST(fs.version == glslTest::MOD_VERSION);
    BOOST_TEST(glslTest::getLinkErrors(vs, fs).empty(), boost::test_tools::per_element());
    // Random textures per kind, the wind, the noise of the bare ground and the colors of the landscape
    BOOST_TEST(fs.getUniformNames()
                 == (std::set<std::string>{"uBare",       "uBareBase",    "uBareNoise",    "uBareToneBase", "uCrack",
                                           "uCrackCells", "uCrackRandom", "uDensityScale", "uDry",          "uDust",
                                           "uFade",       "uGrassCells",  "uGrassRandom",  "uLush",         "uPeriod",
                                           "uShadeScale", "uStone",       "uStoneCells",   "uStoneRandom",  "uWind"}),
               boost::test_tools::per_element());
    for(const char* name : {"uGrassRandom", "uStoneRandom", "uCrackRandom"})
        BOOST_TEST((fs.uniforms.at(name) == glslTest::Variable{"sampler2D"}), name);
    BOOST_TEST(glslTest::getMissingFunctions(fs, glslTest::parse(graphicsMod::worldNoise::getGlsl())).empty(),
               boost::test_tools::per_element());
}

BOOST_AUTO_TEST_CASE(SwampPlantsDenseAtTheRimSparseInTheOpenWater)
{
    const std::array<float, gd::VARIATION_FLOATS> even = {{0.f, 0.f, 0.f, 0.f}};
    const auto total = [](const std::array<float, gd::SWAMP_FLOATS>& p) { return p[0] + p[1] + p[2]; };
    // Without swamp nothing, anywhere
    for(const auto place : {gd::SwampPlace::Land, gd::SwampPlace::Shore, gd::SwampPlace::Water})
        BOOST_TEST(total(gd::getSwampNodeProfile(place, 0.f, 0.f, even)) == 0.f);
    // In the water the plants get sparser with the distance to the land and end far out
    float last = 1e9f;
    for(const float dist : {0.f, 1.f, 2.f, 3.f, 4.f, 8.f})
    {
        const float t = total(gd::getSwampNodeProfile(gd::SwampPlace::Water, dist, 1.f, even));
        BOOST_TEST(t <= last);
        last = t;
    }
    BOOST_TEST(total(gd::getSwampNodeProfile(gd::SwampPlace::Water, 0.5f, 1.f, even)) > 0.8f);
    BOOST_TEST(last == 0.f);
    // Reeds stand in the water, sedges mostly on the rim of the land
    const auto water = gd::getSwampNodeProfile(gd::SwampPlace::Water, 1.f, 1.f, even);
    const auto land = gd::getSwampNodeProfile(gd::SwampPlace::Land, 0.f, 1.f, even);
    BOOST_TEST(water[0] > water[2]);
    BOOST_TEST(land[2] > land[0]);
    // Less swamp (where it blends into a lake): fewer plants
    BOOST_TEST(total(gd::getSwampNodeProfile(gd::SwampPlace::Shore, 0.f, 0.3f, even))
               < total(gd::getSwampNodeProfile(gd::SwampPlace::Shore, 0.f, 1.f, even)));
    // Gaps where the field says bare, denser clumps where it says dense
    const std::array<float, gd::VARIATION_FLOATS> bare = {{0.f, 0.f, 1.f, 0.f}};
    const std::array<float, gd::VARIATION_FLOATS> dense = {{0.f, 1.f, 0.f, 0.f}};
    const auto shore = gd::getSwampNodeProfile(gd::SwampPlace::Shore, 0.f, 1.f, even);
    BOOST_TEST(total(gd::getSwampNodeProfile(gd::SwampPlace::Shore, 0.f, 1.f, bare)) < 0.3f * total(shore));
    BOOST_TEST(total(gd::getSwampNodeProfile(gd::SwampPlace::Shore, 0.f, 1.f, dense)) > total(shore));
}

BOOST_AUTO_TEST_CASE(SwampClumpsFollowTheDensityAndAreFixed)
{
    const std::array<float, gd::SWAMP_FLOATS> none = {{0.f, 0.f, 0.f, 1.f}};
    // (well above 1: even the gaps between the stands are full)
    const std::array<float, gd::SWAMP_FLOATS> reeds = {{3.f, 0.f, 0.f, 1.f}};
    const std::array<float, gd::SWAMP_FLOATS> sedges = {{0.f, 0.f, 0.6f, 1.f}};
    std::vector<gd::SwampClump> c;
    gd::addSwampClumps(c, 7, {{none, none, none}});
    BOOST_TEST(c.empty());
    // Full density: every place of the triangle grows a clump of reeds at the default stage, inside the triangle
    gd::addSwampClumps(c, 7, {{reeds, reeds, reeds}});
    BOOST_TEST(c.size() == gd::SWAMP_SLOTS_SIDE * gd::SWAMP_SLOTS_SIDE);
    for(const auto& clump : c)
    {
        BOOST_TEST(clump.triangle == 7u);
        BOOST_TEST((clump.kind == gd::SwampPlant::Reed));
        BOOST_TEST(clump.presence < gd::getSwampDensityFactor(1));
        BOOST_TEST(clump.b0 >= 0.f);
        BOOST_TEST(clump.b1 >= 0.f);
        BOOST_TEST(clump.b0 + clump.b1 <= 1.0001f);
        BOOST_TEST(clump.height > 0.7f * gd::SWAMP_HEIGHT_PX[0]);
        BOOST_TEST(clump.height < 1.5f * gd::SWAMP_HEIGHT_PX[0]);
    }
    // The same again for the same triangle, others elsewhere
    std::vector<gd::SwampClump> again, other;
    gd::addSwampClumps(again, 7, {{reeds, reeds, reeds}});
    gd::addSwampClumps(other, 8, {{reeds, reeds, reeds}});
    BOOST_TEST_REQUIRE(again.size() == c.size());
    BOOST_TEST(again[3].b0 == c[3].b0);
    BOOST_TEST(again[3].random[2] == c[3].random[2]);
    BOOST_TEST(other[3].b0 != c[3].b0);
    // Less density: fewer clumps, the denser stage more; the sedges where only they grow, and only near their corner
    std::vector<gd::SwampClump> sparse;
    for(unsigned t = 0; t < 200; t++)
        gd::addSwampClumps(sparse, t, {{sedges, none, none}});
    unsigned stage1 = 0, stage2 = 0;
    float b0 = 0.f;
    for(const auto& clump : sparse)
    {
        BOOST_TEST((clump.kind == gd::SwampPlant::Sedge));
        stage1 += clump.presence < gd::getSwampDensityFactor(1) ? 1u : 0u;
        stage2 += clump.presence < gd::getSwampDensityFactor(2) ? 1u : 0u;
        b0 += clump.b0;
    }
    BOOST_TEST_REQUIRE(stage1 > 0u);
    // (density 0.6 at corner 0 only: a mean of 0.2 over the triangle, 16 places)
    BOOST_TEST(stage1 / 200.f == 0.2f * 16.f, boost::test_tools::tolerance(0.15f));
    BOOST_TEST(stage2 > stage1);
    BOOST_TEST(b0 / sparse.size() > 0.45f);
    BOOST_TEST(gd::getSwampDensityFactor(0) == 0.f);
    // The quad holds the clump
    const auto ext = gd::getSwampClumpExtent(gd::SwampPlant::Sedge, 5.f);
    BOOST_TEST(ext[0] > 5.f);
    BOOST_TEST(ext[1] > 5.f);
}

BOOST_AUTO_TEST_CASE(CoastReedsAreThinnerThanTheSwamp)
{
    gd::setCoast(gd::DEFAULT_COAST);
    gd::setCoast(9);
    BOOST_TEST(gd::getCoast() == gd::MAX_COAST);
    gd::setCoast(0);
    BOOST_TEST(gd::getCoast() == 0u);
    BOOST_TEST(!gd::isCoastShown(graphicsMod::frame::current()));
    BOOST_TEST(gd::getCoastDensityFactor(0) == 0.f);
    BOOST_TEST(gd::getCoastDensityFactor(1) < gd::getCoastDensityFactor(2));
    BOOST_TEST(gd::getCoastDensityFactor(2) < gd::getSwampDensityFactor(1));
    // Stages 3 and 4: about 40 percent of stage 2, small lakes fewer, the tufts on the rim only at 4
    BOOST_TEST(gd::getCoastDensityFactor(3)
               < 0.65f * gd::getCoastDensityFactor(2)); // (the number of clumps is not linear: 0.54 gives 41 percent)
    BOOST_TEST(gd::getCoastDensityFactor(4) == gd::getCoastDensityFactor(3));
    BOOST_TEST(gd::getCoastLakeScale(10) < gd::getCoastLakeScale(60));
    BOOST_TEST(gd::getCoastLakeScale(60) < gd::getCoastLakeScale(500));
    BOOST_TEST(gd::getCoastLakeScale(500) == 1.f);
    std::vector<gd::SwampClump> clumps(3);
    clumps[0].presence = 0.1f;
    clumps[1].presence = 0.1f;
    clumps[1].lake = 0.2f;
    clumps[2].presence = 0.1f;
    clumps[2].rim = true;
    BOOST_TEST(gd::countCoastClumps(clumps, 2) == 2u);
    BOOST_TEST(gd::countCoastClumps(clumps, 3) == 2u);
    BOOST_TEST(gd::countCoastClumps(clumps, 4) == 3u);
    const std::array<float, gd::VARIATION_FLOATS> field = {{0.f, 1.f, -1.f, 1.f}};
    const auto rim0 = gd::getCoastRimNodeProfile(0, field);
    const auto rim2 = gd::getCoastRimNodeProfile(2, field);
    BOOST_TEST(rim0[0] + rim0[1] + rim0[2] > rim2[0] + rim2[1] + rim2[2]);
    gd::setCoast(gd::DEFAULT_COAST);
    // Per node never more than the swamp, nothing far out in the water, some at the shore line
    const std::array<float, gd::VARIATION_FLOATS> high = {{0.f, 1.f, -1.f, 1.f}};
    const auto sum = [](const std::array<float, gd::SWAMP_FLOATS>& p) { return p[0] + p[1] + p[2]; };
    const auto shore = gd::getCoastNodeProfile(gd::SwampPlace::Shore, 0.f, high);
    BOOST_TEST(sum(shore) > 0.3f);
    BOOST_TEST(sum(shore) <= sum(gd::getSwampNodeProfile(gd::SwampPlace::Shore, 0.f, 1.f, high)) + 1e-5f);
    BOOST_TEST(sum(gd::getCoastNodeProfile(gd::SwampPlace::Water, 3.f, high)) == 0.f);
}

BOOST_AUTO_TEST_CASE(SwampSwitchAndShaders)
{
    BOOST_TEST(gd::getSwamp() == gd::DEFAULT_SWAMP);
    gd::setSwamp(9);
    BOOST_TEST(gd::getSwamp() == gd::MAX_SWAMP);
    gd::setSwamp(0);
    BOOST_TEST(gd::getSwamp() == 0u);
    BOOST_TEST(!gd::isSwampShown(graphicsMod::frame::current()));
    gd::setSwamp(gd::DEFAULT_SWAMP);
    BOOST_TEST(gd::getInfo().swamp == gd::DEFAULT_SWAMP);
    // The plants sway in the wind of the vertex shader, the fragment shader paints them from the varyings
    const glslTest::Interface vs = glslTest::parse(gd::getSwampVertexShader());
    const glslTest::Interface fs = glslTest::parse(gd::getSwampFragmentShader());
    BOOST_TEST(vs.version == glslTest::MOD_VERSION);
    BOOST_TEST(fs.version == glslTest::MOD_VERSION);
    BOOST_TEST(glslTest::getLinkErrors(vs, fs).empty(), boost::test_tools::per_element());
    BOOST_TEST(vs.getUniformNames() == std::set<std::string>{"uWind"}, boost::test_tools::per_element());
    BOOST_TEST(fs.getUniformNames() == std::set<std::string>{"uShadeScale"}, boost::test_tools::per_element());
}

BOOST_AUTO_TEST_SUITE_END()
