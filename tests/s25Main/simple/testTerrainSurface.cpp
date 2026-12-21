// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlslInterface.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/TerrainDetail.h"
#include "graphicsMod/TerrainLavaGround.h"
#include "graphicsMod/TerrainMountain.h"
#include "graphicsMod/TerrainMountainMeadow.h"
#include "graphicsMod/TerrainNoiseMap.h"
#include "graphicsMod/TerrainSnow.h"
#include "graphicsMod/TerrainSurface.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/terrain/HdGround.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

BOOST_AUTO_TEST_SUITE(TerrainSurfaceSuite)

namespace {
constexpr unsigned W = 16, H = 12;
/// Map of W x H nodes: terrain 0 in rows y < split, terrain 1 below
std::vector<uint16_t> twoTerrains(unsigned split)
{
    std::vector<uint16_t> t(2 * W * H, 0);
    for(unsigned y = split; y < H; y++)
        for(unsigned x = 0; x < W; x++)
            t[(y * W + x) * 2] = t[(y * W + x) * 2 + 1] = 1;
    return t;
}
const graphicsMod::terrainSurface::Transitions::Overlay* findOverlay(const graphicsMod::terrainSurface::Transitions& tr,
                                                                     unsigned triangle, uint16_t id)
{
    const auto range = tr.getOverlays(triangle);
    for(auto* o = range.first; o != range.second; ++o)
        if(o->terrain == id)
            return o;
    return nullptr;
}
} // namespace

BOOST_AUTO_TEST_CASE(WeightsAroundNodes)
{
    graphicsMod::terrainSurface::Transitions tr;
    tr.build(W, H, twoTerrains(6), {true, true});
    // Far from the border: only the own terrain
    BOOST_TEST(tr.getWeight(3, 2, 0) == 1.f);
    BOOST_TEST(tr.getWeight(3, 9, 1) == 1.f);
    // Nodes of row 6 touch 3 triangles of row 5 (terrain 0) and 3 of row 6 (terrain 1)
    BOOST_TEST(tr.getWeight(3, 6, 0) == 0.5f);
    BOOST_TEST(tr.getWeight(3, 6, 1) == 0.5f);
    // Wraps around: row 0 touches row H-1 (terrain 1)
    BOOST_TEST(tr.getWeight(3, 0, 1) == 0.5f);
    BOOST_CHECK_THROW(tr.build(W, H, std::vector<uint16_t>(3), {true}), std::invalid_argument);
}

namespace {
/// Share of each terrain in the image at a point of triangle t: its own terrain, then its overlays on top (in the
/// order of the layers, as drawn), with the coverage the shader computes (bary per corner, noise value n)
std::vector<float> composite(const graphicsMod::terrainSurface::Transitions& tr, unsigned t,
                             const std::vector<uint16_t>& terrain, const std::array<float, 3>& bary, float n,
                             unsigned numTerrains, int sharp = -1)
{
    std::vector<float> mass(numTerrains, 0.f);
    mass[terrain[t]] = 1.f;
    const auto range = tr.getOverlays(t);
    for(auto* o = range.first; o != range.second; ++o)
    {
        const bool isSharp = o->terrain == sharp;
        const float c = graphicsMod::terrainSurface::getLayerAlpha(
          *o, bary, n, graphicsMod::terrainSurface::getMaskAmplitude(isSharp),
          graphicsMod::terrainSurface::getMaskSoftness(isSharp));
        for(float& m : mass)
            m *= 1.f - c;
        mass[o->terrain] += c;
    }
    return mass;
}

/// All pairs of neighbouring triangles with the two nodes of their common edge
std::vector<std::array<unsigned, 4>> neighbourPairs()
{
    std::vector<std::array<unsigned, 4>> pairs;
    for(unsigned a = 0; a < 2 * W * H; a++)
    {
        const auto ca = graphicsMod::terrainSurface::getCorners(W, H, a);
        for(unsigned b = a + 1; b < 2 * W * H; b++)
        {
            const auto cb = graphicsMod::terrainSurface::getCorners(W, H, b);
            std::vector<unsigned> shared;
            for(const unsigned c : ca)
                if(std::find(cb.begin(), cb.end(), c) != cb.end())
                    shared.push_back(c);
            if(shared.size() == 2u)
                pairs.push_back({{a, b, shared[0], shared[1]}});
        }
    }
    return pairs;
}

std::array<float, 3> baryAt(unsigned triangle, unsigned n0, unsigned n1, float s)
{
    const auto c = graphicsMod::terrainSurface::getCorners(W, H, triangle);
    std::array<float, 3> bary{};
    for(unsigned i = 0; i < 3; i++)
        bary[i] = (c[i] == n0 ? 1.f - s : 0.f) + (c[i] == n1 ? s : 0.f);
    return bary;
}
} // namespace

BOOST_AUTO_TEST_CASE(OverlaysAreContinuousAcrossEdges)
{
    graphicsMod::terrainSurface::Transitions tr;
    const auto terrain = twoTerrains(6);
    tr.build(W, H, terrain, {true, true});
    // Triangles with overlays: only near the border
    for(unsigned t = 0; t < 2 * W * H; t++)
    {
        const auto range = tr.getOverlays(t);
        const unsigned row = t / 2 / W;
        // (row 0 touches row H-1 where the map wraps around)
        if((row > 0 && row < 4) || (row > 6 && row < H - 1))
            BOOST_TEST((range.first == range.second));
    }
    // A straight border is not lonely
    const unsigned lower = (6 * W + 4) * 2;
    BOOST_REQUIRE(findOverlay(tr, lower, 1));
    BOOST_TEST(findOverlay(tr, lower, 1)->keep == 0.f);
    // Both sides of every edge show the same
    for(const auto& p : neighbourPairs())
    {
        for(const float s : {0.f, 0.3f, 0.5f, 1.f})
        {
            for(const float n : {-1.f, -0.2f, 0.4f, 1.f})
            {
                const auto a = composite(tr, p[0], terrain, baryAt(p[0], p[2], p[3], s), n, 2);
                const auto b = composite(tr, p[1], terrain, baryAt(p[1], p[2], p[3], s), n, 2);
                for(unsigned k = 0; k < 2; k++)
                    BOOST_TEST(std::fabs(a[k] - b[k]) < 1e-4f);
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(ContinuousWithThreeTerrainsAndHardOnes)
{
    // Patches of three soft terrains (0, 1, 2) and one that keeps its edges (3), e.g. meadows and desert at a coast;
    // with softTriangles some triangles of 3 blend softly (beach). Found in the game (gruen-inseln): with the weights
    // of the pair only, triangles next to hard terrain or with a third terrain showed straight cuts along their edges.
    std::vector<uint16_t> terrain(2 * W * H);
    unsigned seed = 7;
    const auto rnd = [&]() {
        seed = seed * 1103515245u + 12345u;
        return (seed >> 16) & 0x7fff;
    };
    for(unsigned y = 0; y < H; y++)
        for(unsigned x = 0; x < W; x++)
            for(unsigned j = 0; j < 2; j++)
                terrain[(y * W + x) * 2 + j] = static_cast<uint16_t>(((x / 3 + y / 4) + (rnd() % 7 == 0 ? 1 : 0)) % 4);
    std::vector<bool> beach(terrain.size(), false);
    for(unsigned t = 0; t < terrain.size(); t++)
        beach[t] = terrain[t] == 3 && (t / 2) % W < W / 2;
    // (withBeach: also terrain 1 on top of the others, as the water of the coast)
    for(const bool withBeach : {false, true})
    {
        graphicsMod::terrainSurface::Transitions tr;
        tr.build(W, H, terrain, {true, true, true, false}, withBeach ? beach : std::vector<bool>(),
                 withBeach ? std::vector<uint8_t>{0, 2, 1} : std::vector<uint8_t>());
        if(withBeach)
        {
            // Terrain 1 is the last layer everywhere, before it terrain 2
            for(unsigned t = 0; t < terrain.size(); t++)
            {
                const auto range = tr.getOverlays(t);
                for(auto* o = range.first; o != range.second; ++o)
                {
                    BOOST_TEST((o->terrain != 1 || o + 1 == range.second));
                    BOOST_TEST((o->terrain != 2 || o + 1 == range.second || (o + 1)->terrain == 1));
                }
            }
        }
        unsigned checked = 0;
        for(const auto& p : neighbourPairs())
        {
            // Edges with the original edge texture (between a soft and a hard triangle) are no soft transition
            if(tr.isSoftTriangle(p[0]) != tr.isSoftTriangle(p[1]))
                continue;
            if(!tr.isSoftTriangle(p[0]))
                continue;
            BOOST_TEST(tr.isSoftEdge(p[0], p[1]) == (terrain[p[0]] != terrain[p[1]]));
            for(const float s : {0.f, 0.25f, 0.5f, 0.8f, 1.f})
            {
                for(const float n : {-1.f, -0.5f, 0.f, 0.3f, 1.f})
                {
                    const int sharp = withBeach ? 2 : -1;
                    const auto a = composite(tr, p[0], terrain, baryAt(p[0], p[2], p[3], s), n, 4, sharp);
                    const auto b = composite(tr, p[1], terrain, baryAt(p[1], p[2], p[3], s), n, 4, sharp);
                    for(unsigned k = 0; k < 4; k++)
                        BOOST_TEST(std::fabs(a[k] - b[k]) < 1e-4f);
                    checked++;
                }
            }
        }
        BOOST_TEST(checked > 1000u);
        // Beach triangles blend, the others of terrain 3 not
        BOOST_TEST(tr.isSoftTriangle(0) == (terrain[0] != 3 || withBeach));
    }
}

BOOST_AUTO_TEST_CASE(GroupsDoNotBlendIntoEachOther)
{
    // Land (0, group 1), ice (2, group 2) and water (1, group 0) in stripes: ice
    // drawn on top of the land with a sharp border along the line of equal weights showed scallops and spikes of land
    // inside the ice triangles. Land and ice triangles only get the layers of their own group and of the water.
    std::vector<uint16_t> terrain(2 * W * H);
    for(unsigned y = 0; y < H; y++)
        for(unsigned x = 0; x < W; x++)
            for(unsigned j = 0; j < 2; j++)
                terrain[(y * W + x) * 2 + j] =
                  static_cast<uint16_t>(x < 5 ? 0 : (x < 9 ? 2 : (x + y) % 5 == 0 ? 2 : 1));
    graphicsMod::terrainSurface::Transitions tr;
    tr.build(W, H, terrain, {true, true, true}, std::vector<bool>(), {0, 2, 1}, {1, 0, 2});
    for(unsigned t = 0; t < terrain.size(); t++)
    {
        const auto range = tr.getOverlays(t);
        bool land = false, ice = false;
        for(auto* o = range.first; o != range.second; ++o)
        {
            land |= o->terrain == 0;
            ice |= o->terrain == 2;
        }
        if(terrain[t] == 0)
            BOOST_TEST(!ice);
        else if(terrain[t] == 2)
            BOOST_TEST(!land);
    }
    // (without groups the land triangles next to the ice get ice)
    graphicsMod::terrainSurface::Transitions without;
    without.build(W, H, terrain, {true, true, true}, std::vector<bool>(), {0, 2, 1});
    unsigned landWithIce = 0;
    for(unsigned t = 0; t < terrain.size(); t++)
    {
        const auto range = without.getOverlays(t);
        for(auto* o = range.first; o != range.second; ++o)
            landWithIce += terrain[t] == 0 && o->terrain == 2 ? 1u : 0u;
    }
    BOOST_TEST(landWithIce > 0u);
}

BOOST_AUTO_TEST_CASE(LonelyTriangleAndHardTerrain)
{
    std::vector<uint16_t> t(2 * W * H, 0);
    t[(5 * W + 5) * 2] = 1; // single triangle of terrain 1
    t[(8 * W + 8) * 2] = 2; // single triangle of a terrain that is not soft (e.g. water)
    graphicsMod::terrainSurface::Transitions tr;
    tr.build(W, H, t, {true, true, false});
    // The lonely triangle: terrain 0 around it fully (lowest), then its own terrain kept in the middle
    const auto* full = findOverlay(tr, (5 * W + 5) * 2, 0);
    BOOST_REQUIRE(full);
    BOOST_TEST(full->value[0] == full->below[0]);
    const auto* o = findOverlay(tr, (5 * W + 5) * 2, 1);
    BOOST_REQUIRE(o);
    BOOST_TEST(o->keep == 1.f);
    // Not soft: no overlays in it or of it around it
    BOOST_TEST((tr.getOverlays((8 * W + 8) * 2).first == tr.getOverlays((8 * W + 8) * 2).second));
    BOOST_TEST(!findOverlay(tr, (8 * W + 7) * 2 + 1, 2));
    BOOST_TEST(tr.isSoftPair(0, 1));
    BOOST_TEST(!tr.isSoftPair(0, 2));
    BOOST_TEST(!tr.isSoftPair(1, 1));
    BOOST_TEST(!tr.isSoftPair(0, 7));
}

BOOST_AUTO_TEST_CASE(NoiseWrapsWithTheMapAndIsRotated)
{
    std::set<int> angles;
    for(const std::array<float, 2> period :
        {std::array<float, 2>{{64 * 56.f, 64 * 28.f * graphicsMod::frame::GROUND_Y_SCALE}},
         std::array<float, 2>{{40 * 56.f, 256 * 28.f * graphicsMod::frame::GROUND_Y_SCALE}}})
    {
        for(const graphicsMod::terrainSurface::NoiseLayer& layer : graphicsMod::terrainSurface::getNoiseLayers())
        {
            BOOST_TEST(graphicsMod::terrainSurface::getDeterminant(layer) > 1);
            // Not aligned with the map axes
            const float angle = std::fabs(std::fmod(graphicsMod::terrainSurface::getAngle(layer) + 360.f, 90.f));
            BOOST_TEST(angle > 10.f);
            BOOST_TEST(angle < 80.f);
            angles.insert(static_cast<int>(std::round(graphicsMod::terrainSurface::getAngle(layer))));
            const auto cells = graphicsMod::terrainSurface::getCells(layer, period);
            for(unsigned i = 0; i < 2; i++)
            {
                BOOST_TEST(cells[i] >= 1.f);
                BOOST_TEST(cells[i] == std::round(cells[i]));
                // Cell size close to the wanted one
                const float size =
                  period[i] / cells[i] / std::sqrt(float(graphicsMod::terrainSurface::getDeterminant(layer)));
                BOOST_TEST(std::fabs(size / layer.cellSize - 1.f) < 0.5f);
            }
            float minV = 1.f, maxV = -1.f;
            for(float x = 3.5f; x < period[0]; x += period[0] / 37.f)
            {
                for(float y = 1.25f; y < period[1]; y += period[1] / 29.f)
                {
                    const float v = graphicsMod::terrainSurface::evalNoise(layer, cells, period, x, y);
                    BOOST_TEST(v >= -1.f);
                    BOOST_TEST(v <= 1.f);
                    minV = std::min(minV, v);
                    maxV = std::max(maxV, v);
                    // Same value one map period further in both directions (the map wraps around)
                    const float vx = graphicsMod::terrainSurface::evalNoise(layer, cells, period, x + period[0], y);
                    const float vy = graphicsMod::terrainSurface::evalNoise(layer, cells, period, x, y - period[1]);
                    BOOST_TEST(std::fabs(v - vx) < 5e-3f);
                    BOOST_TEST(std::fabs(v - vy) < 5e-3f);
                }
            }
            // Actually varies
            BOOST_TEST(maxV - minV > 0.5f);
        }
    }
    // Different angles between the layers
    BOOST_TEST(angles.size() >= 5u);
}

BOOST_AUTO_TEST_CASE(MaterialsAndSwitch)
{
    using graphicsMod::terrainSurface::Material;
    for(const Material m :
        {Material::Plain, Material::Land, Material::Sand, Material::Mountain, Material::Snow, Material::Ice})
    {
        BOOST_TEST(graphicsMod::terrainSurface::getMaterialParams(m, 0).brightness == 0.f);
        BOOST_TEST(graphicsMod::terrainSurface::getMaterialParams(m, 0).dryness == 0.f);
        // Subtle: at most +-25 % brightness, stronger with the level
        BOOST_TEST(graphicsMod::terrainSurface::getMaterialParams(m, 2).brightness <= 0.25f);
        BOOST_TEST(graphicsMod::terrainSurface::getMaterialParams(m, 2).brightness
                   >= graphicsMod::terrainSurface::getMaterialParams(m, 1).brightness);
    }
    BOOST_TEST(graphicsMod::terrainSurface::getMaterialParams(Material::Snow, 2).dryness == 0.f);
    BOOST_TEST(graphicsMod::terrainSurface::getMaterialParams(Material::Land, 1).dryness > 0.f);
    // Sand has no patches at any level, the land keeps them
    for(unsigned level = 0; level <= 2; level++)
    {
        const auto sand = graphicsMod::terrainSurface::getMaterialParams(Material::Sand, level);
        BOOST_TEST(sand.brightness == 0.f);
        BOOST_TEST(sand.dryness == 0.f);
    }
    BOOST_TEST(graphicsMod::terrainSurface::getMaterialParams(Material::Land, 2).brightness > 0.f);
    // Ice: no dry tint, its material (sheen, noise, grain) at every level, only ice has it
    BOOST_TEST(graphicsMod::terrainSurface::getMaterialParams(Material::Ice, 1).dryness == 0.f);
    BOOST_TEST(graphicsMod::terrainSurface::getMaterialParams(Material::Ice, 0).ice == 1.f);
    BOOST_TEST(graphicsMod::terrainSurface::getMaterialParams(Material::Land, 2).ice == 0.f);

    // Beach: the overlay carries the beach per corner on unit 4, without it 0
    {
        graphicsMod::terrainSurface::Transitions::Overlay ov{};
        std::vector<graphicsMod::terrainSurface::OverlayVertex> out;
        const std::array<std::array<float, 2>, 3> pos = {{{{0.f, 0.f}}, {{1.f, 0.f}}, {{0.f, 1.f}}}};
        const std::array<std::array<float, 3>, 3> col = {{{{1.f, 1.f, 1.f}}, {{1.f, 1.f, 1.f}}, {{1.f, 1.f, 1.f}}}};
        graphicsMod::terrainSurface::appendOverlay(out, ov, pos, pos, col);
        graphicsMod::terrainSurface::appendOverlay(out, ov, pos, pos, col, {{1.f, 0.f, 0.5f}});
        BOOST_TEST(out.size() == 6u);
        BOOST_TEST(out[1].beach == 0.f);
        BOOST_TEST(out[3].beach == 1.f);
        BOOST_TEST(out[5].beach == 0.5f);
        static_assert(offsetof(graphicsMod::terrainSurface::OverlayVertex, beach)
                          - offsetof(graphicsMod::terrainSurface::OverlayVertex, bumpFamily)
                        == 3 * sizeof(float),
                      "the beach is the 4th component of unit 4");
        // (the vertex shader reads unit 4 and hands the beach, with the rock of unit 5, to the fragment shader)
        const glslTest::Interface vs = glslTest::parse(graphicsMod::terrainSurface::getVertexShader());
        BOOST_TEST(vs.uses("gl_MultiTexCoord4"));
        BOOST_TEST((vs.varyings.at("vBorder") == glslTest::Variable{"vec2"}));
    }
    const bool prev = graphicsMod::terrainSurface::isEnabled();
    graphicsMod::terrainSurface::setEnabled(false);
    BOOST_TEST(!graphicsMod::terrainSurface::getInfo().enabled);
    BOOST_TEST(!graphicsMod::terrainSurface::isShown(graphicsMod::frame::current()));
    graphicsMod::terrainSurface::setEnabled(prev);
    graphicsMod::terrainSurface::setVariation(9);
    BOOST_TEST(graphicsMod::terrainSurface::getVariation() == graphicsMod::terrainSurface::MAX_VARIATION);
    graphicsMod::terrainSurface::setVariation(graphicsMod::terrainSurface::DEFAULT_VARIATION);
    graphicsMod::terrainSurface::setBlend(5);
    BOOST_TEST(graphicsMod::terrainSurface::getInfo().blend == graphicsMod::terrainSurface::MAX_BLEND);
    graphicsMod::terrainSurface::setBlend(graphicsMod::terrainSurface::DEFAULT_BLEND);

    std::vector<graphicsMod::terrainSurface::OverlayVertex> vertices;
    graphicsMod::terrainSurface::Transitions::Overlay o{};
    o.terrain = 3;
    o.value = {{0.1f, 0.5f, 0.9f}};
    o.valueEdge = {{0.5f, 0.5f, 0.5f}};
    o.below = {{0.2f, 1.f, 1.f}};
    o.keep = -0.5f;
    graphicsMod::terrainSurface::appendOverlay(vertices, o, {{{{0, 0}}, {{1, 0}}, {{0, 1}}}},
                                               {{{{0, 0}}, {{1, 0}}, {{0, 1}}}},
                                               {{{{0.5f, 0.5f, 0.5f}}, {{0.5f, 0.5f, 0.5f}}, {{0.5f, 0.5f, 0.5f}}}});
    BOOST_TEST(vertices.size() == 3u);
    BOOST_TEST(vertices[2].value == 0.9f);
    BOOST_TEST(vertices[1].bary1 == 1.f);
    BOOST_TEST(vertices[2].bary0 + vertices[2].bary1 == 0.f);
    BOOST_TEST(vertices[0].keep == 0.25f);
    BOOST_TEST(vertices[0].below == 0.2f);
    // Quadratic part of the edge opposite corner 0: 0.5 - (0.5 + 0.9) / 2, the same at all corners
    BOOST_TEST(std::fabs(vertices[2].bumpValue[0] + 0.2f) < 1e-6f);
    BOOST_TEST(vertices[0].bumpValue[1] == vertices[2].bumpValue[1]);
    // P2 interpolation: corner values at the corners, edge values in the middle of the edges
    BOOST_TEST(graphicsMod::terrainSurface::interpolateP2(o.value, o.valueEdge, {{0.f, 1.f, 0.f}}) == 0.5f);
    BOOST_TEST(std::fabs(graphicsMod::terrainSurface::interpolateP2(o.value, o.valueEdge, {{0.f, 0.5f, 0.5f}}) - 0.5f)
               < 1e-6f);
}

BOOST_AUTO_TEST_CASE(IceRimFromItsSettings)
{
    // The bank between land and ice is on by default with a shade 16 world pixels wide and 30 % dark, off without its
    // switch; on, its width in world pixels and the darkening in percent of the settings, as a share; the width as long
    // as the shadows of the sun. The program takes both in one uniform
    namespace ts = graphicsMod::terrainSurface;
    namespace reg = graphicsMod::reg;
    using K = reg::Key;
    const std::array<K, 3> keys = {{K::terrain_ice_rim, K::terrain_ice_rim_px, K::terrain_ice_rim_shade}};
    const std::array<int, 3> defaults = {{1, 16, 30}};
    for(unsigned i = 0; i < keys.size(); i++)
    {
        BOOST_TEST((reg::entry(keys[i]).status == reg::Status::Accepted));
        BOOST_TEST(reg::entry(keys[i]).defaultValue == defaults[i]);
    }
    std::array<int, 3> prev{};
    for(unsigned i = 0; i < keys.size(); i++)
        prev[i] = reg::value(keys[i]);
    reg::set(K::terrain_ice_rim, 0);
    BOOST_TEST(ts::getIceRim().widthPx == 0.f);
    BOOST_TEST(ts::getIceRim().shade == 0.f);
    reg::set(K::terrain_ice_rim, 1);
    reg::set(K::terrain_ice_rim_px, 6);
    reg::set(K::terrain_ice_rim_shade, 25);
    BOOST_TEST(ts::getIceRim().widthPx == 6.f * graphicsMod::frame::getSunLengthScale());
    BOOST_TEST(ts::getIceRim().shade == 0.25f);
    for(unsigned i = 0; i < keys.size(); i++)
        reg::set(keys[i], prev[i]);
    const glslTest::Interface fs = glslTest::parse(ts::getFragmentShader());
    BOOST_TEST_REQUIRE(fs.uniforms.count("uIceRim") == 1u);
    BOOST_TEST((fs.uniforms.at("uIceRim") == glslTest::Variable{"vec2", 0}));
}

BOOST_AUTO_TEST_CASE(HdGroundMipBiasInLevels)
{
    // The shift of the mipmap level of the HD ground is off by default (the level the driver picks) and in hundredths
    // of a level in the settings; the program of the HD ground takes it in levels
    namespace ts = graphicsMod::terrainSurface;
    namespace reg = graphicsMod::reg;
    using K = reg::Key;
    BOOST_TEST(reg::entry(K::terrain_hd_mip_bias_percent).defaultValue == -50);
    const int prev = reg::value(K::terrain_hd_mip_bias_percent);
    reg::set(K::terrain_hd_mip_bias_percent, 0);
    BOOST_TEST(ts::getHdMipBias() == 0.f);
    reg::set(K::terrain_hd_mip_bias_percent, -75);
    BOOST_TEST(ts::getHdMipBias() == -0.75f);
    reg::set(K::terrain_hd_mip_bias_percent, prev);
    const glslTest::Interface fs = glslTest::parse(ts::getFragmentShader());
    BOOST_TEST_REQUIRE(fs.uniforms.count("uHdMipBias") == 1u);
    BOOST_TEST((fs.uniforms.at("uHdMipBias") == glslTest::Variable{"float", 0}));
}

BOOST_AUTO_TEST_CASE(DesertEdgeNarrowOnTop)
{
    // terrain_desert_edge: the ground only walked on (terrain 3, e.g. desert) blends softly as a layer above the other
    // land with a narrower border (its overlays drawn with the narrowing). Both sides of every edge show the same.
    graphicsMod::terrainSurface::setDesertEdge(9);
    BOOST_TEST(graphicsMod::terrainSurface::getDesertEdge() == graphicsMod::terrainSurface::MAX_DESERT_EDGE);
    graphicsMod::terrainSurface::setDesertEdge(0);
    BOOST_TEST(graphicsMod::terrainSurface::getDesertEdge() == 0u);
    BOOST_TEST(graphicsMod::terrainSurface::getDesertEdgeNarrowing(0) == 1.f);
    BOOST_TEST(graphicsMod::terrainSurface::getDesertEdgeNarrowing(1) == 0.25f);
    BOOST_TEST(graphicsMod::terrainSurface::getDesertEdgeNarrowing(2) == 0.5f);
    BOOST_TEST(graphicsMod::terrainSurface::getDesertEdgeNarrowing(graphicsMod::terrainSurface::MAX_DESERT_EDGE)
               == 1.f);

    std::vector<uint16_t> terrain(2 * W * H);
    for(unsigned y = 0; y < H; y++)
        for(unsigned x = 0; x < W; x++)
            for(unsigned j = 0; j < 2; j++)
                terrain[(y * W + x) * 2 + j] = static_cast<uint16_t>((x / 3 + y / 4 + j * (x % 2)) % 4);
    graphicsMod::terrainSurface::Transitions tr;
    tr.build(W, H, terrain, {true, true, true, true}, std::vector<bool>(), {0, 0, 0, 1});
    const float narrow = graphicsMod::terrainSurface::getDesertEdgeNarrowing(1);
    const auto mix = [&](unsigned t, const std::array<float, 3>& bary, float n) {
        std::vector<float> mass(4, 0.f);
        mass[terrain[t]] = 1.f;
        const auto range = tr.getOverlays(t);
        for(auto* o = range.first; o != range.second; ++o)
        {
            // Terrain 3 is the last layer
            BOOST_TEST((o->terrain != 3 || o + 1 == range.second));
            const float k = o->terrain == 3 ? narrow : 1.f;
            const float c = graphicsMod::terrainSurface::getLayerAlpha(
              *o, bary, n, k * graphicsMod::terrainSurface::getMaskAmplitude(false),
              k * graphicsMod::terrainSurface::getMaskSoftness(false));
            for(float& m : mass)
                m *= 1.f - c;
            mass[o->terrain] += c;
        }
        return mass;
    };
    unsigned checked = 0;
    for(const auto& p : neighbourPairs())
    {
        BOOST_TEST(tr.isSoftEdge(p[0], p[1]) == (terrain[p[0]] != terrain[p[1]]));
        for(const float s : {0.f, 0.3f, 0.5f, 1.f})
        {
            for(const float n : {-1.f, 0.f, 0.6f})
            {
                const auto a = mix(p[0], baryAt(p[0], p[2], p[3], s), n);
                const auto b = mix(p[1], baryAt(p[1], p[2], p[3], s), n);
                for(unsigned k = 0; k < 4; k++)
                    BOOST_TEST(std::fabs(a[k] - b[k]) < 1e-4f);
                checked++;
            }
        }
    }
    BOOST_TEST(checked > 1000u);
}

BOOST_AUTO_TEST_CASE(IceIsTheTopLayerOfTheLand)
{
    // The ice (terrain 1) and the snow (terrain 2) both blend softly above the land (terrain 0). The overlays of the
    // ice are drawn after those of all land, so its layer lies above the snow: drawn that way, both sides of every edge
    // show the same (with the ice below the snow, the ice covered whole triangles of snow up to their edges)
    using graphicsMod::terrainSurface::SoftLayer;
    const auto orderOf = [](SoftLayer layer) { return static_cast<uint8_t>(layer); };
    BOOST_TEST(orderOf(SoftLayer::Ice) > orderOf(SoftLayer::AboveLand));
    BOOST_TEST(orderOf(SoftLayer::Water) > orderOf(SoftLayer::Ice));
    constexpr uint16_t ICE = 1;
    std::vector<uint16_t> terrain(2 * W * H);
    for(unsigned y = 0; y < H; y++)
        for(unsigned x = 0; x < W; x++)
            for(unsigned j = 0; j < 2; j++)
                terrain[(y * W + x) * 2 + j] = static_cast<uint16_t>((x / 3 + y / 4 + j * (x % 2)) % 3);
    graphicsMod::terrainSurface::Transitions tr;
    tr.build(W, H, terrain, {true, true, true}, std::vector<bool>(),
             {orderOf(SoftLayer::Land), orderOf(SoftLayer::Ice), orderOf(SoftLayer::AboveLand)});
    const auto drawn = [&](unsigned t, const std::array<float, 3>& bary, float n) {
        std::vector<float> mass(3, 0.f);
        mass[terrain[t]] = 1.f;
        const auto range = tr.getOverlays(t);
        for(const bool ice : {false, true})
        {
            for(auto* o = range.first; o != range.second; ++o)
            {
                if((o->terrain == ICE) != ice)
                    continue;
                const float c = graphicsMod::terrainSurface::getLayerAlpha(
                  *o, bary, n, graphicsMod::terrainSurface::getMaskAmplitude(false),
                  graphicsMod::terrainSurface::getMaskSoftness(false));
                for(float& m : mass)
                    m *= 1.f - c;
                mass[o->terrain] += c;
            }
        }
        return mass;
    };
    unsigned checked = 0;
    for(const auto& p : neighbourPairs())
    {
        for(const float s : {0.f, 0.3f, 0.5f, 1.f})
        {
            for(const float n : {-1.f, 0.f, 0.6f})
            {
                const auto a = drawn(p[0], baryAt(p[0], p[2], p[3], s), n);
                const auto b = drawn(p[1], baryAt(p[1], p[2], p[3], s), n);
                for(unsigned k = 0; k < 3; k++)
                    BOOST_TEST(std::fabs(a[k] - b[k]) < 1e-4f);
                checked++;
            }
        }
    }
    BOOST_TEST(checked > 1000u);
}

BOOST_AUTO_TEST_CASE(EdgeWeightsOnlyWhereNeeded)
{
    // Two triangles of a terrain in another one (ends 2/6): the middle of their edge stays theirs
    BOOST_TEST(std::fabs(graphicsMod::terrainSurface::limitEdgeWeight(1.f, 1.f / 3.f) - 0.9f) < 1e-6f);
    // ... and the other way round for the terrain around
    BOOST_TEST(std::fabs(graphicsMod::terrainSurface::limitEdgeWeight(0.f, 2.f / 3.f) - 0.1f) < 1e-6f);
    // Straight border: beside it (ends 0.5 and 1) a smaller rise than the full share, on it (0.5) linear
    BOOST_TEST(std::fabs(graphicsMod::terrainSurface::limitEdgeWeight(1.f, 0.75f) - 0.9f) < 1e-6f);
    BOOST_TEST(graphicsMod::terrainSurface::limitEdgeWeight(0.5f, 0.5f) == 0.5f);
    BOOST_TEST(graphicsMod::terrainSurface::limitEdgeWeight(1.f, 1.f) == 1.f);
    BOOST_TEST(graphicsMod::terrainSurface::limitEdgeWeight(0.f, 0.f) == 0.f);
    // Never back towards the mean
    BOOST_TEST(graphicsMod::terrainSurface::limitEdgeWeight(1.f, 0.95f) == 0.95f);
}

BOOST_AUTO_TEST_CASE(TriangleAcrossEachEdge)
{
    graphicsMod::terrainSurface::Transitions tr;
    tr.build(W, H, twoTerrains(6), {true, true});
    for(unsigned t = 0; t < 2 * W * H; t++)
    {
        const auto c = graphicsMod::terrainSurface::getCorners(W, H, t);
        for(unsigned i = 0; i < 3; i++)
        {
            const unsigned a = tr.getAcross(t, i);
            BOOST_TEST(a != t);
            const auto ca = graphicsMod::terrainSurface::getCorners(W, H, a);
            for(const unsigned k : {(i + 1) % 3, (i + 2) % 3})
                BOOST_TEST((std::find(ca.begin(), ca.end(), c[k]) != ca.end()));
            BOOST_TEST((std::find(ca.begin(), ca.end(), c[i]) == ca.end()));
        }
    }
}

BOOST_AUTO_TEST_CASE(NoSeamBetweenTrianglesOfOneTerrain)
{
    // Found in the game: two meadow triangles between two nodes that each touch savannah and
    // several meadows showed a line of sand along their common edge: with linear node weights the edge was half
    // savannah, and the savannah as the lowest layer won against the meadows (each below half of the sum up to it).
    // Terrains: 0 savannah (lowest), 1 steppe (same family as savannah), 2, 3 meadows (one family)
    std::vector<uint16_t> terrain(2 * W * H, 2);
    for(unsigned y = 0; y < H; y++)
        for(unsigned x = 0; x < W; x++)
            for(unsigned j = 0; j < 2; j++)
                terrain[(y * W + x) * 2 + j] = static_cast<uint16_t>((x + 2 * j + y) % 3 == 0 ? 3 : 2);
    // A band of savannah and steppe in row 4 and row 7, two meadow triangles of row 5/6 between them
    for(unsigned x = 0; x < W; x++)
    {
        terrain[(4 * W + x) * 2] = terrain[(4 * W + x) * 2 + 1] = x % 3 == 0 ? 1 : 0;
        terrain[(7 * W + x) * 2] = terrain[(7 * W + x) * 2 + 1] = 0;
    }
    const std::vector<uint16_t> family = {0, 0, 2, 2};
    for(const bool withFamilies : {false, true})
    {
        graphicsMod::terrainSurface::Transitions tr;
        tr.build(W, H, terrain, {true, true, true, true}, std::vector<bool>(), std::vector<uint8_t>(),
                 std::vector<uint8_t>(), withFamilies ? family : std::vector<uint16_t>());
        // Continuous across all edges
        for(const auto& p : neighbourPairs())
        {
            for(const float s : {0.f, 0.3f, 0.5f, 1.f})
            {
                for(const float n : {-1.f, 0.f, 0.6f})
                {
                    const auto a = composite(tr, p[0], terrain, baryAt(p[0], p[2], p[3], s), n, 4);
                    const auto b = composite(tr, p[1], terrain, baryAt(p[1], p[2], p[3], s), n, 4);
                    for(unsigned k = 0; k < 4; k++)
                        BOOST_TEST(std::fabs(a[k] - b[k]) < 1e-4f, "families " << withFamilies << " triangles " << p[0]
                                                                               << "/" << p[1] << " s " << s << " n "
                                                                               << n << " terrain " << k);
                }
            }
        }
        if(!withFamilies)
            continue;
        // In the middle of every edge between two meadow triangles the meadows cover (at any noise)
        unsigned checked = 0;
        for(const auto& p : neighbourPairs())
        {
            if(terrain[p[0]] < 2 || terrain[p[1]] < 2)
                continue;
            for(const float n : {-1.f, 0.f, 1.f})
            {
                const auto m = composite(tr, p[0], terrain, baryAt(p[0], p[2], p[3], 0.5f), n, 4);
                BOOST_TEST(m[2] + m[3] > 0.95f);
                checked++;
            }
        }
        BOOST_TEST(checked > 100u);
    }
    // Families: a node of row 9 with 2/6 savannah (lowest) and the rest split between the two meadows shows meadow
    std::vector<uint16_t> split(2 * W * H, 2);
    for(unsigned y = 8; y < 10; y++)
        for(unsigned x = 0; x < W; x++)
            for(unsigned j = 0; j < 2; j++)
                split[(y * W + x) * 2 + j] = static_cast<uint16_t>((x + j) % 2 == 0 ? 3 : 2);
    split[(8 * W + 5) * 2] = split[(8 * W + 5) * 2 + 1] = 0;
    // node (5, 9), odd row: its NW triangles are those of (5, 8) (savannah), the other four 2 of each meadow
    for(const bool withFamilies : {false, true})
    {
        graphicsMod::terrainSurface::Transitions tr;
        tr.build(W, H, split, {true, true, true, true}, std::vector<bool>(), std::vector<uint8_t>(),
                 std::vector<uint8_t>(), withFamilies ? family : std::vector<uint16_t>());
        BOOST_TEST(tr.getWeight(5, 9, 0) > 0.3f);
        BOOST_TEST(tr.getWeight(5, 9, 2) < 0.5f);
        BOOST_TEST(tr.getWeight(5, 9, 3) < 0.5f);
        const auto m = composite(tr, (9 * W + 5) * 2, split, {{1.f, 0.f, 0.f}}, 0.f, 4);
        // (without families the savannah wins there)
        BOOST_TEST((m[2] + m[3] > 0.9f) == withFamilies);
    }
}

BOOST_AUTO_TEST_CASE(FeaturesArePartOfTheTerrainProgram)
{
    namespace ts = graphicsMod::terrainSurface;
    const glslTest::Interface vs = glslTest::parse(ts::getVertexShader());
    const glslTest::Interface fs = glslTest::parse(ts::getFragmentShader());
    BOOST_TEST(vs.version == glslTest::MOD_VERSION);
    BOOST_TEST(fs.version == glslTest::MOD_VERSION);
    BOOST_TEST(glslTest::getLinkErrors(vs, fs).empty(), boost::test_tools::per_element());
    // The noise layers of the variation as the code uploads them
    BOOST_TEST((vs.uniforms.at("uCells") == glslTest::Variable{"vec2", ts::NUM_NOISE_LAYERS}));
    BOOST_TEST((vs.uniforms.at("uLattice") == glslTest::Variable{"vec4", ts::NUM_NOISE_LAYERS}));
    // Each feature of the ground brings its functions, uniforms and varyings (without a version line of its own)
    const std::vector<std::pair<std::string, std::string>> features = {
      {"detail", graphicsMod::terrainDetail::getGlsl()},
      {"snow", graphicsMod::terrainSnow::getGlsl()},
      {"mountain", graphicsMod::terrainMountain::getGlsl()},
      {"mountain meadow", graphicsMod::terrainMountainMeadow::getGlsl()},
      {"lava ground", graphicsMod::terrainLavaGround::getGlsl()},
      {"hd ground", graphicsMod::hdGround::getGlsl()},
      {"noise map", graphicsMod::terrainNoiseMap::getGlsl()},
    };
    for(const auto& feature : features)
    {
        BOOST_TEST_CONTEXT(feature.first)
        {
            const glslTest::Interface part = glslTest::parse(feature.second);
            BOOST_TEST(part.version == 0u);
            for(const std::string& function : part.functions)
                BOOST_TEST(fs.functions.count(function) == 1u, function);
            for(const auto& uniform : part.uniforms)
            {
                BOOST_TEST_REQUIRE(fs.uniforms.count(uniform.first) == 1u, uniform.first);
                BOOST_TEST(fs.uniforms.at(uniform.first) == uniform.second, uniform.first);
            }
            for(const auto& varying : part.varyings)
            {
                BOOST_TEST_REQUIRE(vs.varyings.count(varying.first) == 1u, varying.first);
                BOOST_TEST(vs.varyings.at(varying.first) == varying.second, varying.first);
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(NoiseMapFineEnoughOrNone)
{
    namespace ts = graphicsMod::terrainSurface;
    namespace nm = graphicsMod::terrainNoiseMap;
    // The finest layer of the map (layer 9) spans several texels, also at the coarsest texel
    BOOST_TEST(nm::MAX_TEXEL_PX * 2.f <= ts::getNoiseLayers()[9].cellSize);
    // A map of 64 x 64 nodes: a texel per TEXEL_PX ground pixels
    const std::array<float, 2> small = {{64.f * 56.f, 64.f * 28.f * graphicsMod::frame::GROUND_Y_SCALE}};
    const std::array<unsigned, 2> size = nm::getSize(small, 16384);
    BOOST_TEST(size[0] == static_cast<unsigned>(std::ceil(small[0] / nm::TEXEL_PX)));
    BOOST_TEST(size[1] == static_cast<unsigned>(std::ceil(small[1] / nm::TEXEL_PX)));
    // 256 x 256 nodes: limited to MAX_TEXELS, the texels coarser but not beyond MAX_TEXEL_PX
    const std::array<float, 2> large = {{256.f * 56.f, 256.f * 28.f * graphicsMod::frame::GROUND_Y_SCALE}};
    const std::array<unsigned, 2> limited = nm::getSize(large, 16384);
    BOOST_TEST(limited[0] == nm::MAX_TEXELS);
    BOOST_TEST(large[0] / static_cast<float>(limited[0]) <= nm::MAX_TEXEL_PX);
    // The driver allows less: then fewer texels, or no map where they would get too coarse
    BOOST_TEST((nm::getSize(small, 2048) == std::array<unsigned, 2>{{1792u, 1552u}}));
    BOOST_TEST((nm::getSize(large, 2048) == std::array<unsigned, 2>{{0u, 0u}}));
    // 1024 x 1024 nodes: no map, the shader computes the noise
    const std::array<float, 2> huge = {{1024.f * 56.f, 1024.f * 28.f * graphicsMod::frame::GROUND_Y_SCALE}};
    BOOST_TEST((nm::getSize(huge, 16384) == std::array<unsigned, 2>{{0u, 0u}}));
}

BOOST_AUTO_TEST_CASE(NoiseMapIsBakedWithTheFunctionsTheShaderReads)
{
    namespace ts = graphicsMod::terrainSurface;
    namespace nm = graphicsMod::terrainNoiseMap;
    const glslTest::Interface fs = glslTest::parse(ts::getFragmentShader());
    BOOST_TEST(fs.uniforms.at("uNoiseMap").type == "sampler2D");
    BOOST_TEST((fs.uniforms.at("uNoiseMapScale") == glslTest::Variable{"vec2", 0}));
    const glslTest::Interface bake = glslTest::parse(
      std::string("#version 120\n") + graphicsMod::glsl::Source("terrain/TerrainSurface.noise.glsl").text()
      + nm::getGlsl() + graphicsMod::glsl::Source("terrain/TerrainNoiseMap.bake.frag.glsl").text());
    const glslTest::Interface vs = glslTest::parse(graphicsMod::glsl::Source("light/ObjectShadow.vert.glsl").text());
    BOOST_TEST(glslTest::getLinkErrors(vs, bake).empty(), boost::test_tools::per_element());
    BOOST_TEST(bake.functions.count("terrainNoiseOf") == 1u);
    // The uniforms the code sets for the bake: the layers as for the terrain and the size of a texel
    BOOST_TEST((bake.uniforms.at("uCells") == glslTest::Variable{"vec2", ts::NUM_NOISE_LAYERS}));
    BOOST_TEST((bake.uniforms.at("uLattice") == glslTest::Variable{"vec4", ts::NUM_NOISE_LAYERS}));
    BOOST_TEST((bake.uniforms.at("uPeriod") == glslTest::Variable{"vec2", 0}));
    BOOST_TEST((bake.uniforms.at("uTexelPx") == glslTest::Variable{"vec2", 0}));
    BOOST_TEST(bake.uses("gl_FragCoord"));
}

BOOST_AUTO_TEST_SUITE_END()
