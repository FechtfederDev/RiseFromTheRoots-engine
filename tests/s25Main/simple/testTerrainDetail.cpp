// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlslInterface.h"
#include "graphicsMod/TerrainDetail.h"
#include "graphicsMod/TerrainMatte.h"
#include "graphicsMod/TerrainPaint.h"
#include "graphicsMod/TerrainSurface.h"
#include "graphicsMod/frame/FrameContext.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

namespace td = graphicsMod::terrainDetail;

BOOST_AUTO_TEST_SUITE(TerrainDetailSuite)

BOOST_AUTO_TEST_CASE(KindsByLandscape)
{
    // Greenland: meadows (also on the mountains), savannah and steppe, desert; nothing on the mountains (they look
    // like the original until their new look), snow, swamp, water and lava
    for(const uint8_t id : {0x08, 0x09, 0x0A, 0x0F, 0x12})
        BOOST_TEST((td::getKind(0, false, id) == td::Kind::Meadow), id);
    BOOST_TEST((td::getKind(0, false, 0x00) == td::Kind::Steppe));
    BOOST_TEST((td::getKind(0, false, 0x0E) == td::Kind::Steppe));
    BOOST_TEST((td::getKind(0, false, 0x04) == td::Kind::Sand));
    BOOST_TEST((td::getKind(0, false, 0x07) == td::Kind::Sand));
    for(const uint8_t id : {0x01, 0x0B, 0x0C, 0x0D, 0x22, 0x02, 0x03, 0x05, 0x06, 0x10, 0x13})
        BOOST_TEST((td::getKind(0, false, id) == td::Kind::None), id);
    // Wasteland: pastures and the cobbles at the lava dry grass (Steppe), steppe and wasteland dry soil
    for(const uint8_t id : {0x08, 0x09, 0x0A, 0x0F, 0x12})
        BOOST_TEST((td::getKind(1, false, id) == td::Kind::Steppe), id);
    BOOST_TEST((td::getKind(1, false, 0x00) == td::Kind::Dry));
    BOOST_TEST((td::getKind(1, false, 0x04) == td::Kind::Dry));
    BOOST_TEST((td::getKind(1, false, 0x0C) == td::Kind::None));
    // Winter: no detail (taiga, tundra, drift ice, ice, snow)
    for(const uint8_t id : {0x00, 0x08, 0x09, 0x0A, 0x0E, 0x0F, 0x02})
        BOOST_TEST((td::getKind(2, true, id) == td::Kind::None), id);
    BOOST_TEST((td::getKind(2, true, 0x04) == td::Kind::None));
    BOOST_TEST((td::getKind(2, true, 0x12) == td::Kind::None));
    BOOST_TEST((td::getKind(2, true, 0x01) == td::Kind::None));
}

BOOST_AUTO_TEST_CASE(WeightsLevelsAndZoom)
{
    const auto sum = [](const td::Weights& w) { return w.patches + w.lichen; };
    BOOST_TEST(sum(td::getWeights(td::Kind::None)) == 0.f);
    BOOST_TEST(td::getWeights(td::Kind::Meadow).patches > 0.f);
    BOOST_TEST(td::getWeights(td::Kind::Dry).patches > td::getWeights(td::Kind::Meadow).patches);
    BOOST_TEST(td::getWeights(td::Kind::Meadow).lichen == 0.f);
    BOOST_TEST(td::getWeights(td::Kind::Rock).lichen > 0.f);
    BOOST_TEST(td::getWeights(td::Kind::Sand).patches > 0.f);
    // Levels: 0 off, rising
    BOOST_TEST(td::getLevelGain(0) == 0.f);
    for(unsigned l = 1; l <= td::MAX_LEVEL; l++)
        BOOST_TEST(td::getLevelGain(l) > td::getLevelGain(l - 1));
    BOOST_TEST(td::getLevelGain(td::DEFAULT_LEVEL) == 1.f);
    // Zoom: full zoomed in (zoom 3), less zoomed out, calm at zoom 0.5
    BOOST_TEST(td::getZoomGain(1.f / 3.f) == 1.f);
    BOOST_TEST(td::getZoomGain(1.f) < 1.f);
    BOOST_TEST(td::getZoomGain(1.f) > 0.7f);
    BOOST_TEST(td::getZoomGain(2.f) < 0.5f);
    for(float f = 0.2f; f < 3.f; f += 0.1f)
        BOOST_TEST(td::getZoomGain(f + 0.1f) <= td::getZoomGain(f));
}

BOOST_AUTO_TEST_CASE(Switch)
{
    td::setLevel(7);
    BOOST_TEST(td::getLevel() == td::MAX_LEVEL);
    BOOST_TEST(td::isOn());
    td::setLevel(0);
    BOOST_TEST(!td::isOn());
    td::setLevel(td::DEFAULT_LEVEL);
    BOOST_TEST(td::getLevel() == 2u);
}

BOOST_AUTO_TEST_CASE(StylesAndCalmZone)
{
    // Default: the calm style (fine grain halved, calm zone around objects); the fine style as first introduced
    td::setStyle(td::DEFAULT_STYLE);
    BOOST_TEST(td::DEFAULT_STYLE == static_cast<unsigned>(td::Style::Calm));
    BOOST_TEST(td::getFineGain(0) == 1.f);
    BOOST_TEST(td::getCoarseGain(0) == 1.f);
    BOOST_TEST(td::getCalmZone(0) == 0.f);
    BOOST_TEST(td::getFineGain(1) == 0.5f);
    BOOST_TEST(td::getCoarseGain(1) > td::getFineGain(1));
    BOOST_TEST(td::getCoarseGain(1) < 1.f);
    BOOST_TEST(td::getCalmZone(1) > 0.f);
    BOOST_TEST(td::getCalmZone(1) < 1.f);
    // Painted: none of the grain terms, a calm zone as well
    BOOST_TEST(td::getFineGain(2) == 0.f);
    BOOST_TEST(td::getCoarseGain(2) == 0.f);
    BOOST_TEST(td::getCalmZone(2) > 0.f);
    BOOST_TEST(td::getCalmZone(2) < 1.f);
    // Matte: half of the grain and the coarse terms (the matte texture adds the fine structure), a weaker calm zone
    // than calm (the ground around buildings was the smoothest)
    BOOST_TEST(td::MAX_STYLE == static_cast<unsigned>(td::Style::Matte));
    BOOST_TEST(td::getFineGain(3) == 0.5f);
    BOOST_TEST(td::getCoarseGain(3) == 0.5f);
    BOOST_TEST(td::getCalmZone(3) > 0.f);
    BOOST_TEST(td::getCalmZone(3) < td::getCalmZone(1));
    td::setStyle(9);
    BOOST_TEST(td::getStyle() == td::MAX_STYLE);
    td::setStyle(td::DEFAULT_STYLE);
    // Calm of a node: full on an occupied node, less next to occupied ones, never as much as on one
    BOOST_TEST(td::getNodeCalm(true, 0) == 1.f);
    BOOST_TEST(td::getNodeCalm(false, 0) == 0.f);
    BOOST_TEST(td::getNodeCalm(false, 1) > 0.f);
    BOOST_TEST(td::getNodeCalm(false, 2) >= td::getNodeCalm(false, 1));
    BOOST_TEST(td::getNodeCalm(false, 6) < 1.f);
}

BOOST_AUTO_TEST_CASE(TextureWrapsAndKeepsTheMeanOnEveryLevel)
{
    const unsigned n = td::DETAIL_TEXTURE_SIZE;
    const auto levels = td::makeTexture(n);
    BOOST_TEST_REQUIRE(levels.size() == 9u); // 256 ... 1
    BOOST_TEST(levels.back().size() == 4u);
    // The same texture every time (integer hash)
    BOOST_TEST((td::makeTexture(n)[0] == levels[0]));
    // Mean per channel on every level as on level 0 (the detail keeps the colors of the terrain when zoomed out)
    const auto means = td::getChannelMeans(levels[0]);
    for(const auto& level : levels)
    {
        const auto m = td::getChannelMeans(level);
        for(unsigned k = 0; k < 4; k++)
            BOOST_TEST(std::abs(m[k] - means[k]) < 1.5f / 255.f);
    }
    // The channel in use has structure (g, b and a are free)
    for(unsigned k : {0u})
    {
        double sq = 0.;
        for(unsigned i = 0; i < n * n; i++)
            sq += std::pow(levels[0][i * 4 + k] / 255. - means[k], 2);
        BOOST_TEST(std::sqrt(sq / (n * n)) > 0.05, k);
    }
    // Tileable: the step across the border is not larger than inside (per channel, mean absolute step between
    // neighbouring columns and rows)
    for(unsigned k = 0; k < 4; k++)
    {
        double inside = 0., border = 0.;
        for(unsigned y = 0; y < n; y++)
        {
            for(unsigned x = 0; x + 1 < n; x++)
                inside += std::abs(levels[0][(y * n + x) * 4 + k] - levels[0][(y * n + x + 1) * 4 + k]);
            border += std::abs(levels[0][(y * n + n - 1) * 4 + k] - levels[0][(y * n) * 4 + k]);
            border += std::abs(levels[0][((n - 1) * n + y) * 4 + k] - levels[0][y * 4 + k]);
        }
        inside /= n * (n - 1.);
        border /= 2. * n;
        BOOST_TEST(border < 1.5 * inside + 1., k);
    }
}

BOOST_AUTO_TEST_CASE(LayersWrapWithTheMapAndKeepTheirSize)
{
    // Map of 128 x 128 nodes: 56 x 28 pixels per node, y on the ground plane (on small maps the rounding of the
    // repeats changes the size of the coarse layer more)
    const std::array<float, 2> period = {{128.f * 56.f, 128.f * 28.f * graphicsMod::frame::GROUND_Y_SCALE}};
    for(const auto& layer : td::getLayers())
    {
        const auto m = td::getUvMatrix(layer, period);
        // One map period moves the texture coordinates by whole repeats: no seam at the border of the map
        for(const auto& step : {std::array<float, 2>{{period[0], 0.f}}, std::array<float, 2>{{0.f, period[1]}}})
        {
            const float u = m[0] * step[0] + m[1] * step[1], v = m[2] * step[0] + m[3] * step[1];
            BOOST_TEST(std::abs(u - std::round(u)) < 1e-3f);
            BOOST_TEST(std::abs(v - std::round(v)) < 1e-3f);
        }
        // A texel is about the size of the layer (the rounding of the repeats changes it by a few percent)
        for(unsigned axis = 0; axis < 2; axis++)
        {
            const float perPx = std::hypot(m[axis], m[2 + axis]) * td::DETAIL_TEXTURE_SIZE;
            BOOST_TEST(std::abs(1.f / perPx / layer.texelPx[axis] - 1.f) < 0.08f);
        }
    }
    // The fine layer is not rotated (blades stand upright), the others are
    BOOST_TEST(td::getLayers()[0].lattice[1] == 0);
    BOOST_TEST(td::getLayers()[1].lattice[1] != 0);
    BOOST_TEST(td::getLayers()[2].lattice[1] != 0);
}

BOOST_AUTO_TEST_CASE(PaintedTextureWeightsAndSoftening)
{
    const unsigned n = graphicsMod::terrainPaint::PAINT_TEXTURE_SIZE;
    const auto levels = graphicsMod::terrainPaint::makeTexture(n);
    BOOST_TEST_REQUIRE(levels.size() == 9u); // 256 ... 1
    BOOST_TEST((graphicsMod::terrainPaint::makeTexture(n)[0] == levels[0]));
    const auto means = td::getChannelMeans(levels[0]);
    for(const auto& level : levels)
    {
        const auto m = td::getChannelMeans(level);
        for(unsigned k = 0; k < 4; k++)
            BOOST_TEST(std::abs(m[k] - means[k]) < 1.5f / 255.f);
    }
    // Every channel has structure, but in soft shapes: neighbouring texels differ much less than the spread
    for(unsigned k = 0; k < 4; k++)
    {
        double sq = 0., diff = 0.;
        for(unsigned y = 0; y < n; y++)
            for(unsigned x = 0; x < n; x++)
            {
                const double v = levels[0][(y * n + x) * 4 + k] / 255.;
                sq += std::pow(v - means[k], 2);
                diff += std::pow(v - levels[0][(y * n + (x + 1) % n) * 4 + k] / 255., 2);
            }
        BOOST_TEST(sq / (n * n) > 0.002);
        BOOST_TEST(diff < sq);
    }
    // No painted ground where there is no detail; the dithering is softened more with the level
    const auto& none = graphicsMod::terrainPaint::getWeights(td::Kind::None);
    BOOST_TEST(none.tone + none.bevel + none.grass + none.pebbles + none.patches + none.toneCoarse == 0.f);
    BOOST_TEST(graphicsMod::terrainPaint::getWeights(td::Kind::Meadow).grass > 0.f);
    BOOST_TEST(graphicsMod::terrainPaint::getSoftening(0) == 0.f);
    for(unsigned level = 1; level <= td::MAX_LEVEL; level++)
        BOOST_TEST(graphicsMod::terrainPaint::getSoftening(level)
                   >= graphicsMod::terrainPaint::getSoftening(level - 1));
}

BOOST_AUTO_TEST_CASE(MatteTextureWeightsAndLayers)
{
    const unsigned n = graphicsMod::terrainMatte::MATTE_TEXTURE_SIZE;
    const auto levels = graphicsMod::terrainMatte::makeTexture(n);
    BOOST_TEST_REQUIRE(levels.size() == 10u); // 512 ... 1
    BOOST_TEST((graphicsMod::terrainMatte::makeTexture(n)[0] == levels[0]));
    // Mean per channel on every level as on level 0: zoomed out the ground keeps its brightness and color
    const auto means = td::getChannelMeans(levels[0]);
    for(const auto& level : levels)
    {
        const auto m = td::getChannelMeans(level);
        for(unsigned k = 0; k < 4; k++)
            BOOST_TEST(std::abs(m[k] - means[k]) < 1.5f / 255.f);
    }
    // Every channel has structure (the sparse clumps cover less of the ground). The micro gaps are skewed: the dark
    // side reaches further from the mean than the light side (matte: shadows between blades stronger than the light
    // grains). The clumps have both: shadows on the ground and light blade tips.
    for(unsigned k = 0; k < 4; k++)
    {
        std::vector<double> v(static_cast<size_t>(n) * n);
        double sq = 0.;
        for(unsigned i = 0; i < n * n; i++)
        {
            v[i] = levels[0][i * 4 + k] / 255. - means[k];
            sq += v[i] * v[i];
        }
        BOOST_TEST(std::sqrt(sq / (n * n)) > (k == 2 ? 0.02 : 0.04), k);
        if(k == 3)
            continue;
        std::sort(v.begin(), v.end());
        const double p2 = v[v.size() / 50], p98 = v[v.size() - 1 - v.size() / 50];
        if(k == 0)
            BOOST_TEST(-p2 > 1.5 * p98);
        else
        {
            BOOST_TEST(p2 < -0.04, k);
            BOOST_TEST(p98 > 0.04, k);
        }
    }
    // Tileable
    for(unsigned k = 0; k < 4; k++)
    {
        double inside = 0., border = 0.;
        for(unsigned y = 0; y < n; y++)
        {
            for(unsigned x = 0; x + 1 < n; x++)
                inside += std::abs(levels[0][(y * n + x) * 4 + k] - levels[0][(y * n + x + 1) * 4 + k]);
            border += std::abs(levels[0][(y * n + n - 1) * 4 + k] - levels[0][(y * n) * 4 + k]);
            border += std::abs(levels[0][((n - 1) * n + y) * 4 + k] - levels[0][y * 4 + k]);
        }
        BOOST_TEST(border / (2. * n) < 1.5 * inside / (n * (n - 1.)) + 1., k);
    }
    // Nothing where there is no detail, grass gets the clumps, sand only the gaps; the dry tint keeps the luminance
    const auto sum = [](const graphicsMod::terrainMatte::Weights& w) {
        return w.gaps + w.gapsFine + w.clumps + w.sparse + w.tone;
    };
    BOOST_TEST(sum(graphicsMod::terrainMatte::getWeights(td::Kind::None)) == 0.f);
    BOOST_TEST(graphicsMod::terrainMatte::getWeights(td::Kind::Meadow).clumps > 0.f);
    BOOST_TEST(graphicsMod::terrainMatte::getWeights(td::Kind::Steppe).sparse
               > graphicsMod::terrainMatte::getWeights(td::Kind::Steppe).clumps);
    // The beach stays clean: no matte terms, less grain, softened zoomed in as before
    const auto& sand = graphicsMod::terrainMatte::getWeights(td::Kind::Sand);
    BOOST_TEST(sand.gaps + sand.gapsFine + sand.clumps + sand.sparse + sand.tone == 0.f);
    BOOST_TEST(sand.grain < 0.5f);
    BOOST_TEST(sand.zoomSoft == 1.f);
    BOOST_TEST(graphicsMod::terrainMatte::getWeights(td::Kind::Meadow).grain == 1.f);
    const auto& dry = graphicsMod::terrainMatte::getDryTint();
    BOOST_TEST(std::abs(0.299f * dry[0] + 0.587f * dry[1] + 0.114f * dry[2]) < 0.01f);
    // Zoomed in the dithering of the grass is not softened with this style
    BOOST_TEST(graphicsMod::terrainMatte::getWeights(td::Kind::Meadow).zoomSoft < 0.5f);
    // The layer of the clumps is not rotated (their light is baked in for the screen), the fine one is; both square on
    // the screen (y in ground pixels sqrt(3) times x)
    BOOST_TEST(graphicsMod::terrainMatte::getLayers()[0].lattice[1] == 0);
    BOOST_TEST(graphicsMod::terrainMatte::getLayers()[1].lattice[1] != 0);
    for(const auto& layer : graphicsMod::terrainMatte::getLayers())
        BOOST_TEST(std::abs(layer.texelPx[1] / layer.texelPx[0] - std::sqrt(3.f)) < 0.01f);
}

BOOST_AUTO_TEST_CASE(GlslSources)
{
    // Detail, painted and matte look: a function each, switched by a uniform, with a texture of its own (part of the
    // terrain program, TerrainSurfaceSuite/FeaturesArePartOfTheTerrainProgram)
    const glslTest::Interface glsl = glslTest::parse(td::getGlsl());
    BOOST_TEST(glsl.functions
                 == (std::set<std::string>{"detailUv", "terrainDetail", "terrainMatte", "terrainPaint", "terrainSmooth",
                                           "terrainSoft"}),
               boost::test_tools::per_element());
    for(const char* name : {"uDetailOn", "uPaintOn", "uMatteOn", "uDetailCalm"})
        BOOST_TEST((glsl.uniforms.at(name) == glslTest::Variable{"float"}), name);
    for(const char* name : {"uDetailTex", "uPaintTex", "uMatteTex"})
        BOOST_TEST((glsl.uniforms.at(name) == glslTest::Variable{"sampler2D"}), name);
    // Calm zone: an attribute per vertex on unit CALM_UNIT, handed to the detail
    BOOST_TEST((glsl.varyings.at("vCalm") == glslTest::Variable{"float"}));
    const glslTest::Interface vertex = glslTest::parse(graphicsMod::terrainSurface::getVertexShader());
    BOOST_TEST(vertex.uses("gl_MultiTexCoord" + std::to_string(td::CALM_UNIT)));
}

BOOST_AUTO_TEST_SUITE_END()
