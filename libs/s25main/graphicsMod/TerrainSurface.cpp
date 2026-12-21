// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "TerrainSurface.h"
#include "CaptureMask.h"
#include "Register.h"
#include "TerrainDetail.h"
#include "TerrainLavaGround.h"
#include "TerrainMountain.h"
#include "TerrainMountainMeadow.h"
#include "TerrainNoiseMap.h"
#include "TerrainSnow.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/core/StreamArrays.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/terrain/HdGround.h"
#include "graphicsMod/terrain/MountainColour.h"
#include "graphicsMod/terrain/MountainLook.h"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>

namespace graphicsMod::terrainSurface {
namespace reg = graphicsMod::reg;

namespace {
    // Shared by both stages: periodic value noise on a rotated lattice (see NoiseLayer)
    const graphicsMod::glsl::Source NOISE_GLSL("terrain/TerrainSurface.noise.glsl");

    // GLSL 1.20 with the fixed function inputs, so the terrain renderer keeps its vertex arrays.
    const graphicsMod::glsl::Source VERTEX_SHADER("terrain/TerrainSurface.vert.glsl");

    const graphicsMod::glsl::Source FRAGMENT_SHADER("terrain/TerrainSurface.frag.glsl");

    // Layers 0-5 in the vertex shader (0, 1 brightness, 2, 3 dryness, 4, 5 domain warp), 6 fine brightness and 7-9
    // the mask of the transitions in the fragment shader. Lattices rotated by different angles (26.6, 63.4, 18.4,
    // 33.7, 71.6, 56.3 degrees...), so no layer lines up with the map axes or another layer.
    const std::array<NoiseLayer, NUM_NOISE_LAYERS> NOISE_LAYERS = {{
      {300.f, {{2, 1, -1, 2}}},
      {140.f, {{1, -2, 2, 1}}},
      {420.f, {{3, 1, -1, 3}}},
      {190.f, {{3, -2, 2, 3}}},
      {380.f, {{1, 3, -3, 1}}},
      {380.f, {{2, -3, 3, 2}}},
      {60.f, {{1, 3, -3, 1}}},
      {46.f, {{3, 2, -2, 3}}},
      {21.f, {{1, -2, 2, 1}}},
      {9.f, {{3, 1, -1, 3}}},
    }};
    // Domain warp in ground pixels
    constexpr float WARP_PX = 120.f;
    // Mask of the transitions: amplitude of the noise and half width of the soft border
    constexpr float MASK_AMPLITUDE = 0.3f;
    constexpr float MASK_SOFTNESS = 0.09f;
    // Half width of the border of sharp overlays
    constexpr float SHARP_SOFTNESS = 0.02f;
    // Farthest the weight in the middle of an edge goes from the mean of its end nodes (towards the share of the
    // triangles on both sides; terrainSurface::limitEdgeWeight)
    constexpr float EDGE_LIMIT = 0.9f;

    struct Program
    {
        gl::Program program;
        GLint period = -1, cells = -1, lattice = -1, groundY = -1, warp = -1, texture = -1, shadeScale = -1;
        GLint bright = -1, dry = -1, overlay = -1, maskAmp = -1, soft = -1, ice = -1, iceSurface = -1, texel = -1,
              narrow = -1, iceRim = -1;
    };

    struct State
    {
        bool iceMaterial = true;
        std::string error;
        Program prog;
        terrainNoiseMap::NoiseMap noiseMap;
    };
    /// The program belongs to a GL context: a new one creates it again
    void releaseGl(bool /*contextCurrent*/);
    State& state()
    {
        static State s;
        static const bool registered = (graphicsMod::glContext::addReleaser(releaseGl), true);
        (void)registered;
        return s;
    }
    void releaseGl(bool /*contextCurrent*/)
    {
        State& s = state();
        s.prog = Program{};
        s.noiseMap = terrainNoiseMap::NoiseMap{};
    }

    /// Program for the current GL context, created on first use. nullptr if the driver lacks something.
    const Program* getProgram()
    {
        State& s = state();
        if(s.prog.program.isValid() || reg::isFailed(reg::Key::terrain))
            return s.prog.program.isValid() ? &s.prog : nullptr;
        try
        {
            graphicsMod::fallback::require(glCreateShader && glUseProgram && glClientActiveTexture,
                                           "OpenGL shaders (2.0) are not available");
            Program& p = s.prog;
            p.program = graphicsMod::glProgram::build(getVertexShader(), getFragmentShader(), "terrain shader (vertex)",
                                                      "terrain shader (fragment)", "terrain shader (link)");
            const GLuint program = p.program.get();
            p.period = glGetUniformLocation(program, "uPeriod");
            p.cells = glGetUniformLocation(program, "uCells");
            p.lattice = glGetUniformLocation(program, "uLattice");
            p.groundY = glGetUniformLocation(program, "uGroundY");
            p.warp = glGetUniformLocation(program, "uWarp");
            p.texture = glGetUniformLocation(program, "uTexture");
            p.shadeScale = glGetUniformLocation(program, "uShadeScale");
            p.bright = glGetUniformLocation(program, "uBright");
            p.dry = glGetUniformLocation(program, "uDry");
            p.overlay = glGetUniformLocation(program, "uOverlay");
            p.maskAmp = glGetUniformLocation(program, "uMaskAmp");
            p.soft = glGetUniformLocation(program, "uSoft");
            p.narrow = glGetUniformLocation(program, "uNarrow");
            p.ice = glGetUniformLocation(program, "uIce");
            p.iceSurface = glGetUniformLocation(program, "uIceSurface");
            p.texel = glGetUniformLocation(program, "uTexel");
            p.iceRim = glGetUniformLocation(program, "uIceRim");
            LOG.write("Terrain surface shader ready\n");
        } catch(const std::exception& e)
        {
            reg::fail(reg::Key::terrain, e.what());
            s.error = e.what();
            LOG.write("Terrain surface shader is not available, drawing the original terrain: %1%\n") % s.error;
            return nullptr;
        }
        return &s.prog;
    }

    float glslMod(float x, float y) { return x - y * std::floor(x / y); }
} // namespace

void setEnabled(bool enabled)
{
    reg::set(reg::Key::terrain, enabled ? 1 : 0);
}

bool isEnabled()
{
    return (reg::value(reg::Key::terrain) != 0);
}

static_assert(static_cast<int>(MAX_VARIATION) == reg::entry(reg::Key::terrain_variation).maxValue);
void setVariation(unsigned variation)
{
    reg::set(reg::Key::terrain_variation, static_cast<int>(std::min(variation, MAX_VARIATION)));
}

unsigned getVariation()
{
    return static_cast<unsigned>(reg::value(reg::Key::terrain_variation));
}

static_assert(static_cast<int>(MAX_BLEND) == reg::entry(reg::Key::terrain_blend).maxValue);
void setBlend(unsigned blend)
{
    reg::set(reg::Key::terrain_blend, static_cast<int>(std::min(blend, MAX_BLEND)));
}

unsigned getBlend()
{
    return static_cast<unsigned>(reg::value(reg::Key::terrain_blend));
}

void setIceMaterial(bool on)
{
    state().iceMaterial = on;
}

bool isIceMaterialOn()
{
    return state().iceMaterial;
}

static_assert(static_cast<int>(MAX_DESERT_EDGE) == reg::entry(reg::Key::terrain_desert_edge).maxValue);
void setDesertEdge(unsigned level)
{
    reg::set(reg::Key::terrain_desert_edge, static_cast<int>(std::min(level, MAX_DESERT_EDGE)));
}

unsigned getDesertEdge()
{
    return static_cast<unsigned>(reg::value(reg::Key::terrain_desert_edge));
}

IceRim getIceRim()
{
    if(reg::value(reg::Key::terrain_ice_rim) == 0)
        return {0.f, 0.f};
    return {static_cast<float>(reg::value(reg::Key::terrain_ice_rim_px)) * frame::getSunLengthScale(),
            static_cast<float>(reg::value(reg::Key::terrain_ice_rim_shade)) / 100.f};
}

float getHdMipBias()
{
    // The switch is in hundredths of a mipmap level
    constexpr float hundredthsPerLevel = 100.f;
    return static_cast<float>(reg::value(reg::Key::terrain_hd_mip_bias_percent)) / hundredthsPerLevel;
}

float getDesertEdgeNarrowing(unsigned level)
{
    constexpr std::array<float, MAX_DESERT_EDGE + 1> NARROWING = {{1.f, 0.25f, 0.5f, 1.f}};
    return NARROWING[std::min(level, MAX_DESERT_EDGE)];
}

bool isAvailable()
{
#ifdef RTTR_TERRAIN_SHADER
    return true;
#else
    return false;
#endif
}

bool isShown(const graphicsMod::frame::FrameContext& context)
{
    return isAvailable() && (reg::value(reg::Key::terrain) != 0) && !reg::isFailed(reg::Key::terrain)
           && context.isLookActive() && !captureMask::isActive();
}

bool isBlendShown(const graphicsMod::frame::FrameContext& context)
{
    return static_cast<unsigned>(reg::value(reg::Key::terrain_blend)) > 0 && isShown(context);
}

bool isCoastShown(const graphicsMod::frame::FrameContext& context)
{
    return static_cast<unsigned>(reg::value(reg::Key::terrain_blend)) >= BLEND_COAST && isShown(context);
}

MaterialParams getMaterialParams(Material material, unsigned variation)
{
    const float level = std::min(variation, MAX_VARIATION) * 0.5f;
    switch(material)
    {
        case Material::Land: return {0.2f * level, 0.9f * level, 0.f};
        case Material::Mountain: return {0.16f * level, 0.3f * level, 0.f};
        case Material::Snow: return {0.08f * level, 0.f, 0.f};
        // (the ice does not depend on the variation: it matches the water surface next to it)
        case Material::Ice: return {0.06f * level, 0.f, 1.f};
        // (the large patches of the land would lie on the sand as flecks)
        case Material::Sand:
        case Material::Plain: break;
    }
    return {0.f, 0.f, 0.f};
}

const std::array<NoiseLayer, NUM_NOISE_LAYERS>& getNoiseLayers()
{
    return NOISE_LAYERS;
}

int getDeterminant(const NoiseLayer& layer)
{
    const auto& b = layer.lattice;
    return b[0] * b[3] - b[1] * b[2];
}

float getAngle(const NoiseLayer& layer)
{
    // Image of the first axis of p in the lattice coordinates
    const auto& b = layer.lattice;
    return static_cast<float>(std::atan2(static_cast<double>(b[2]), static_cast<double>(b[0])) * 180.
                              / 3.141592653589793);
}

std::array<float, 2> getCells(const NoiseLayer& layer, const std::array<float, 2>& periodPx)
{
    // |B p| = sqrt(det) |p|: one cell of the lattice spans period / cells / sqrt(det) ground pixels
    const float scale = std::sqrt(static_cast<float>(getDeterminant(layer)));
    std::array<float, 2> cells;
    for(unsigned i = 0; i < 2; i++)
        cells[i] = std::max(1.f, std::round(periodPx[i] / (scale * layer.cellSize)));
    return cells;
}

namespace {
    /// The uniforms uCells and uLattice of all layers (TerrainSurface.noise.glsl) for a map period in ground pixels
    struct NoiseUniforms
    {
        std::array<float, 2 * NUM_NOISE_LAYERS> cells;
        std::array<float, 4 * NUM_NOISE_LAYERS> lattice;
    };
    NoiseUniforms getNoiseUniforms(const std::array<float, 2>& periodPx)
    {
        NoiseUniforms out;
        for(unsigned k = 0; k < NUM_NOISE_LAYERS; k++)
        {
            const auto c = getCells(NOISE_LAYERS[k], periodPx);
            out.cells[2 * k] = c[0];
            out.cells[2 * k + 1] = c[1];
            for(unsigned i = 0; i < 4; i++)
                out.lattice[4 * k + i] = static_cast<float>(NOISE_LAYERS[k].lattice[i]);
        }
        return out;
    }
} // namespace

float evalNoise(const NoiseLayer& layer, const std::array<float, 2>& cells, const std::array<float, 2>& periodPx,
                float groundX, float groundY)
{
    const auto& b = layer.lattice;
    const float px = groundX / periodPx[0] * cells[0], py = groundY / periodPx[1] * cells[1];
    const float qx = b[0] * px + b[1] * py, qy = b[2] * px + b[3] * py;
    const float ix = std::floor(qx), iy = std::floor(qy);
    const float fx = qx - ix, fy = qy - iy;
    const auto fade = [](float f) { return f * f * f * (f * (f * 6.f - 15.f) + 10.f); };
    const float ux = fade(fx), uy = fade(fy);
    const float det = static_cast<float>(getDeterminant(layer));
    const float mx = det * cells[0], my = det * cells[1];
    const auto h = [&](float x, float y) {
        const float kx = b[3] * x - b[1] * y, ky = -b[2] * x + b[0] * y;
        return math::hashCell(std::floor(glslMod(kx + 0.5f, mx)), std::floor(glslMod(ky + 0.5f, my)));
    };
    const float h00 = h(ix, iy), h10 = h(ix + 1, iy), h01 = h(ix, iy + 1), h11 = h(ix + 1, iy + 1);
    const float a = h00 + (h10 - h00) * ux, c = h01 + (h11 - h01) * ux;
    return 2.f * (a + (c - a) * uy) - 1.f;
}

std::array<unsigned, 3> getCorners(unsigned width, unsigned height, unsigned triangle)
{
    const unsigned node = triangle / 2, x = node % width, y = node / width;
    if(triangle % 2 == 0)
        return {{node, math::neighbourIndex(x, y, 5, width, height), math::neighbourIndex(x, y, 4, width, height)}};
    return {{node, math::neighbourIndex(x, y, 4, width, height), math::neighbourIndex(x, y, 3, width, height)}};
}

void Transitions::build(unsigned width, unsigned height, const std::vector<uint16_t>& terrain,
                        const std::vector<bool>& soft, const std::vector<bool>& softTriangles,
                        const std::vector<uint8_t>& order, const std::vector<uint8_t>& group,
                        const std::vector<uint16_t>& family)
{
    width_ = width;
    height_ = height;
    const unsigned numNodes = width * height;
    if(terrain.size() != 2u * numNodes)
        throw std::invalid_argument("Transitions: need 2 triangles per node");
    if(!softTriangles.empty() && softTriangles.size() != terrain.size())
        throw std::invalid_argument("Transitions: need one soft flag per triangle");
    terrain_ = terrain;
    soft_ = soft;
    family_ = family;
    softTriangle_.assign(terrain.size(), false);
    for(unsigned t = 0; t < terrain.size(); t++)
        softTriangle_[t] =
          (terrain[t] < soft.size() && soft[terrain[t]]) || (!softTriangles.empty() && softTriangles[t]);
    first_.assign(2u * numNodes + 1u, 0u);
    overlays_.clear();

    const auto groupOf = [&](uint16_t id) { return id < group.size() ? group[id] : uint8_t(0); };
    const auto level = [&](uint16_t id) { return id < order.size() ? order[id] : uint8_t(0); };
    std::vector<uint16_t> present;
    for(unsigned t = 0; t < 2u * numNodes; t++)
    {
        first_[t] = static_cast<unsigned>(overlays_.size());
        if(!softTriangle_[t])
            continue;
        const uint16_t own = terrain_[t];
        const auto corners = getCorners(width, height, t);
        const uint8_t ownGroup = groupOf(own);
        // Soft terrains at the corners of the triangle (including its own), in the order they are drawn; a triangle of
        // a group leaves out the other groups
        present.clear();
        for(const unsigned c : corners)
        {
            for(const unsigned n : around(c))
            {
                const uint8_t g = groupOf(terrain_[n]);
                if(ownGroup != 0 && g != 0 && g != ownGroup)
                    continue;
                if(softTriangle_[n] && std::find(present.begin(), present.end(), terrain_[n]) == present.end())
                    present.push_back(terrain_[n]);
            }
        }
        if(present.size() < 2u)
            continue;
        // (by the order of the terrains, then by family, then by id: e.g. the water of the coast last, the members of
        // a family one after the other)
        std::sort(present.begin(), present.end(), [&](uint16_t a, uint16_t b) {
            if(level(a) != level(b))
                return level(a) < level(b);
            if(familyOf(a) != familyOf(b))
                return familyOf(a) < familyOf(b);
            return a < b;
        });
        // Rare around the triangle (a single triangle has 1/6 at its corners, a straight border 2/3 on average)
        const uint16_t ownFamily = familyOf(own);
        float meanOwn = 0.f;
        for(unsigned i = 0; i < 3; i++)
            meanOwn += familyWeightOf(corners[i], ownFamily) / 3.f;
        const float lonely = std::clamp((0.6f - meanOwn) / 0.35f, 0.f, 1.f);
        // Layers in the order of the ids, each with its weight, the sum of the weights of its family up to it, the
        // weight of its family and the sum of the weights of the families up to its own, at the corners and in the
        // middle of the edges. They only depend on the nodes and the edges, so both sides of every edge show the same.
        std::array<float, 3> belowFamilies{}, belowFamiliesEdge{}, inFamily{}, inFamilyEdge{};
        for(unsigned k = 0; k < present.size(); k++)
        {
            const uint16_t id = present[k];
            const uint16_t fam = familyOf(id);
            const bool firstOfFamily = k == 0 || familyOf(present[k - 1]) != fam;
            Overlay o;
            o.terrain = id;
            if(firstOfFamily)
            {
                inFamily = {};
                inFamilyEdge = {};
            }
            for(unsigned i = 0; i < 3; i++)
            {
                o.value[i] = weightOf(corners[i], id);
                o.family[i] = familyWeightOf(corners[i], fam);
            }
            for(unsigned i = 0; i < 3; i++)
            {
                const unsigned j = (i + 1) % 3, l = (i + 2) % 3;
                o.valueEdge[i] = limitEdgeWeight(edgeWeightOf(t, i, id, false), 0.5f * (o.value[j] + o.value[l]));
                o.familyEdge[i] = limitEdgeWeight(edgeWeightOf(t, i, fam, true), 0.5f * (o.family[j] + o.family[l]));
                if(firstOfFamily)
                {
                    belowFamilies[i] += o.family[i];
                    belowFamiliesEdge[i] += o.familyEdge[i];
                }
                inFamily[i] += o.value[i];
                inFamilyEdge[i] += o.valueEdge[i];
                o.below[i] = inFamily[i];
                o.belowEdge[i] = inFamilyEdge[i];
                o.total[i] = belowFamilies[i];
                o.totalEdge[i] = belowFamiliesEdge[i];
            }
            // Lonely triangles keep their family in the middle: the own family drawn more, the others less there
            o.keep = fam == ownFamily ? lonely : -lonely;
            // (the triangle draws its own terrain first: as the lowest layer it needs no overlay)
            if(k > 0 || id != own)
                overlays_.push_back(o);
        }
    }
    first_[2u * numNodes] = static_cast<unsigned>(overlays_.size());
}

float limitEdgeWeight(float edge, float meanOfEnds)
{
    // Only as far as needed to keep the middle of the edge on the side of its triangles: towards the edge weight, but
    // not beyond EDGE_LIMIT (1 - EDGE_LIMIT), and never back towards the mean
    if(edge > meanOfEnds)
        return std::max(meanOfEnds, std::min(edge, EDGE_LIMIT));
    return std::min(meanOfEnds, std::max(edge, 1.f - EDGE_LIMIT));
}

unsigned Transitions::getAcross(unsigned triangle, unsigned corner) const
{
    // Triangle 2n (node, SW, SE): across SW-SE triangle 1 of SW, across node-SE triangle 2n+1, across node-SW
    // triangle 1 of W. Triangle 2n+1 (node, SE, E): across SE-E triangle 0 of E, across node-E triangle 0 of NE,
    // across node-SE triangle 2n.
    const unsigned node = triangle / 2, x = node % width_, y = node / width_;
    if(triangle % 2u == 0)
    {
        switch(corner)
        {
            case 0: return math::neighbourIndex(x, y, 5, width_, height_) * 2 + 1;
            case 1: return triangle + 1;
            default: return math::neighbourIndex(x, y, 0, width_, height_) * 2 + 1;
        }
    }
    switch(corner)
    {
        case 0: return math::neighbourIndex(x, y, 3, width_, height_) * 2;
        case 1: return math::neighbourIndex(x, y, 2, width_, height_) * 2;
        default: return triangle - 1;
    }
}

float Transitions::familyWeightOf(unsigned node, uint16_t fam) const
{
    unsigned n = 0, all = 0;
    for(const unsigned t : around(node))
    {
        if(!softTriangle_[t])
            continue;
        all++;
        n += familyOf(terrain_[t]) == fam ? 1u : 0u;
    }
    return all ? static_cast<float>(n) / static_cast<float>(all) : 0.f;
}

float Transitions::edgeWeightOf(unsigned triangle, unsigned corner, uint16_t id, bool isFamily) const
{
    // Share among the soft triangles on both sides of the edge
    unsigned n = 0, all = 0;
    for(const unsigned t : {triangle, getAcross(triangle, corner)})
    {
        if(!softTriangle_[t])
            continue;
        all++;
        n += (isFamily ? familyOf(terrain_[t]) : terrain_[t]) == id ? 1u : 0u;
    }
    return all ? static_cast<float>(n) / static_cast<float>(all) : 0.f;
}

std::array<unsigned, 6> Transitions::around(unsigned node) const
{
    // Triangles around a node: its own two, 1 of W, 0 and 1 of NW, 0 of NE
    const unsigned x = node % width_, y = node / width_;
    const unsigned w = math::neighbourIndex(x, y, 0, width_, height_),
                   nw = math::neighbourIndex(x, y, 1, width_, height_),
                   ne = math::neighbourIndex(x, y, 2, width_, height_);
    return {{node * 2, node * 2 + 1, w * 2 + 1, nw * 2, nw * 2 + 1, ne * 2}};
}

float Transitions::weightOf(unsigned node, uint16_t id) const
{
    // Share among the soft triangles around the node: terrains that keep their edges do not count
    unsigned n = 0, all = 0;
    for(const unsigned t : around(node))
    {
        if(!softTriangle_[t])
            continue;
        all++;
        n += terrain_[t] == id ? 1u : 0u;
    }
    return all ? static_cast<float>(n) / static_cast<float>(all) : 0.f;
}

std::pair<const Transitions::Overlay*, const Transitions::Overlay*> Transitions::getOverlays(unsigned triangle) const
{
    if(triangle + 1u >= first_.size())
        return {nullptr, nullptr};
    const Overlay* base = overlays_.data();
    return {base + first_[triangle], base + first_[triangle + 1]};
}

bool Transitions::isSoftPair(uint16_t a, uint16_t b) const
{
    return a != b && a < soft_.size() && b < soft_.size() && soft_[a] && soft_[b];
}

bool Transitions::isSoftEdge(unsigned triangleA, unsigned triangleB) const
{
    return triangleA < softTriangle_.size() && triangleB < softTriangle_.size() && softTriangle_[triangleA]
           && softTriangle_[triangleB] && terrain_[triangleA] != terrain_[triangleB];
}

bool Transitions::isSoftTriangle(unsigned triangle) const
{
    return triangle < softTriangle_.size() && softTriangle_[triangle];
}

float Transitions::getWeight(unsigned x, unsigned y, uint16_t id) const
{
    return weightOf(y * width_ + x, id);
}

float interpolateP2(const std::array<float, 3>& corner, const std::array<float, 3>& edge,
                    const std::array<float, 3>& bary)
{
    float v = 0.f;
    for(unsigned i = 0; i < 3; i++)
    {
        const unsigned j = (i + 1) % 3, k = (i + 2) % 3;
        v += corner[i] * bary[i] + 4.f * bary[j] * bary[k] * (edge[i] - 0.5f * (corner[j] + corner[k]));
    }
    return v;
}

float getLayerAlpha(const Transitions::Overlay& o, const std::array<float, 3>& bary, float n, float amplitude,
                    float softness)
{
    const float w = std::max(interpolateP2(o.value, o.valueEdge, bary), 0.f);
    const float s = std::max(interpolateP2(o.below, o.belowEdge, bary), w);
    const float fam = std::max(interpolateP2(o.family, o.familyEdge, bary), s);
    const float tot = std::max(interpolateP2(o.total, o.totalEdge, bary), fam);
    const float share = tot > 1e-4f ? fam / tot : 1.f;
    const float middle = 27.f * bary[0] * bary[1] * bary[2];
    const float v = share + 0.65f * o.keep * middle + amplitude * n;
    const float e0 = 0.5f - softness, e1 = 0.5f + softness;
    const float x = std::clamp((v - e0) / (e1 - e0), 0.f, 1.f);
    const float c = x * x * (3.f - 2.f * x);
    const float den = fam * (1.f - c) + s * c;
    return den > 1e-5f ? std::min(w * c / den, 1.f) : (tot > 1e-4f ? 0.f : 1.f);
}

float getMaskAmplitude(bool sharp)
{
    return sharp ? 0.f : MASK_AMPLITUDE;
}

float getMaskSoftness(bool sharp)
{
    return sharp ? SHARP_SOFTNESS : MASK_SOFTNESS;
}

static_assert(sizeof(OverlayVertex) == 33 * sizeof(float), "OverlayVertex is read as a packed client array");

void appendOverlay(std::vector<OverlayVertex>& out, const Transitions::Overlay& overlay,
                   const std::array<std::array<float, 2>, 3>& pos, const std::array<std::array<float, 2>, 3>& tex,
                   const std::array<std::array<float, 3>, 3>& color, const std::array<float, 3>& beach,
                   const std::array<float, 3>& calm, const std::array<std::array<float, 4>, 3>& mount,
                   const std::array<float, 3>& rock)
{
    // Quadratic parts per edge (opposite corner i): value in the middle minus the mean of the end corners
    const auto bumps = [](const std::array<float, 3>& corner, const std::array<float, 3>& edge) {
        std::array<float, 3> b;
        for(unsigned i = 0; i < 3; i++)
            b[i] = edge[i] - 0.5f * (corner[(i + 1) % 3] + corner[(i + 2) % 3]);
        return b;
    };
    const auto bv = bumps(overlay.value, overlay.valueEdge), bb = bumps(overlay.below, overlay.belowEdge),
               bf = bumps(overlay.family, overlay.familyEdge), bt = bumps(overlay.total, overlay.totalEdge);
    for(unsigned i = 0; i < 3; i++)
    {
        OverlayVertex v;
        v.x = pos[i][0];
        v.y = pos[i][1];
        v.u = tex[i][0];
        v.v = tex[i][1];
        v.r = color[i][0];
        v.g = color[i][1];
        v.b = color[i][2];
        // (colors are 0..1: keep -1..1 goes into the alpha as 0..1)
        v.keep = 0.5f + 0.5f * overlay.keep;
        v.value = overlay.value[i];
        v.below = overlay.below[i];
        v.family = overlay.family[i];
        v.total = overlay.total[i];
        v.bumpValue = bv;
        v.bumpBelow = bb;
        v.bumpFamily = bf;
        v.bumpTotal = bt;
        v.bary0 = i == 0 ? 1.f : 0.f;
        v.bary1 = i == 1 ? 1.f : 0.f;
        v.beach = beach[i];
        v.rock = rock[i];
        v.calm = calm[i];
        v.mount = mount[i];
        out.push_back(v);
    }
}

const char* getVertexShader()
{
    static graphicsMod::glsl::Joined source(
      [] { return std::string("#version 120\n") + NOISE_GLSL.text() + VERTEX_SHADER.text(); });
    return source.text();
}

const char* getFragmentShader()
{
    static graphicsMod::glsl::Joined source([] {
        return std::string("#version 120\n") + NOISE_GLSL.text() + terrainNoiseMap::getGlsl() + terrainDetail::getGlsl()
               + terrainMountain::getGlsl() + terrainSnow::getGlsl() + terrainLavaGround::getGlsl()
               + terrainMountainMeadow::getGlsl() + hdGround::getGlsl() + mountainLook::getGlsl()
               + mountainColour::getGlsl() + FRAGMENT_SHADER.text();
    });
    return source.text();
}

Info getInfo()
{
    const State& s = state();
    Info info;
    info.available = isAvailable();
    info.enabled = isEnabled();
    info.variation = getVariation();
    info.blend = getBlend();
    info.failed = reg::isFailed(reg::Key::terrain);
    info.error = s.error;
    return info;
}

DrawScope::DrawScope(const graphicsMod::frame::FrameContext& context, Material material,
                     const std::array<float, 2>& periodPx, float shadeScale, bool edges, terrainDetail::Kind detail,
                     const std::array<float, 2>& textureExtent, const terrainMountain::Look& mountain, bool lavaGround,
                     const terrainMountainMeadow::Palette* meadow, const hdGround::Paint* hd)
    : active_(false)
{
    if(!isShown(context))
        return;
    if(periodPx[0] <= 0 || periodPx[1] <= 0)
        return;
    const Program* prog = getProgram();
    if(!prog)
        return;
    if(material == Material::Ice && !isIceMaterialOn())
        material = Material::Land;
    const std::array<float, 2> period = {{periodPx[0], periodPx[1] * frame::GROUND_Y_SCALE}};
    const NoiseUniforms noise = getNoiseUniforms(period);
    // (the HD ground texture replaces what the looks below paint on the original texture; on the edges it takes the
    // place of their colors, their shape stays)
    const bool isHd = hd && hd->tile;
    if(isHd)
    {
        detail = terrainDetail::Kind::None;
        lavaGround = false;
        meadow = nullptr;
    }
    const MaterialParams params = getMaterialParams(material, getVariation());
    glUseProgram(prog->program.get());
    glUniform2f(prog->period, period[0], period[1]);
    glUniform2fv(prog->cells, NUM_NOISE_LAYERS, noise.cells.data());
    glUniform4fv(prog->lattice, NUM_NOISE_LAYERS, noise.lattice.data());
    state().noiseMap.apply(prog->program.get(), period, [&noise](unsigned program) {
        glUniform2fv(glGetUniformLocation(program, "uCells"), NUM_NOISE_LAYERS, noise.cells.data());
        glUniform4fv(glGetUniformLocation(program, "uLattice"), NUM_NOISE_LAYERS, noise.lattice.data());
    });
    glUniform1f(prog->groundY, frame::GROUND_Y_SCALE);
    glUniform1f(prog->warp, WARP_PX);
    glUniform1i(prog->texture, 0);
    glUniform1f(prog->shadeScale, shadeScale);
    glUniform1f(prog->bright, params.brightness);
    glUniform1f(prog->dry, params.dryness);
    glUniform1f(prog->ice, params.ice);
    glUniform1f(prog->iceSurface, edges ? 0.f : 1.f);
    const IceRim rim = params.ice > 0.f && !edges ? getIceRim() : IceRim{0.f, 0.f};
    glUniform2f(prog->iceRim, rim.widthPx, rim.shade);
    // (texel of the texture bound on unit 0, for smoothing the ice)
    GLint texW = 0, texH = 0;
    if(params.ice > 0.f)
    {
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &texW);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &texH);
    }
    glUniform2f(prog->texel, texW > 0 ? 1.f / texW : 0.f, texH > 0 ? 1.f / texH : 0.f);
    glUniform1f(prog->overlay, 0.f);
    glUniform1f(prog->maskAmp, MASK_AMPLITUDE);
    glUniform1f(prog->soft, MASK_SOFTNESS);
    glUniform1f(prog->narrow, 1.f);
    terrainDetail::apply(prog->program.get(), detail, period, edges ? std::array<float, 2>{{0.f, 0.f}} : textureExtent);
    // (the caller marks snow it does not show with a mean color below 0)
    terrainSnow::apply(prog->program.get(), mountain.meanColor,
                       material != Material::Snow || edges || isHd || mountain.meanColor[0] < 0.f, period);
    terrainLavaGround::apply(prog->program.get(), lavaGround, edges ? std::array<float, 2>{{0.f, 0.f}} : textureExtent);
    terrainMountainMeadow::apply(prog->program.get(), edges ? nullptr : meadow, period);
    hdGround::apply(prog->program.get(), isHd ? hd : nullptr, period, getHdMipBias());
    mountainLook::apply(prog->program.get(), mountain.rock && !edges);
    mountainColour::apply(prog->program.get(), mountain.isRockTerrain);
    active_ = true;
}

DrawScope::~DrawScope()
{
    if(active_)
        glUseProgram(0);
}

void DrawScope::drawOverlays(const std::vector<OverlayVertex>& vertices, bool sharp, float narrowing) const
{
    if(!active_ || vertices.empty())
        return;
    GLint prevBuffer = 0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuffer);
    const OverlayVertex* data = vertices.data();
    // (the vertices in one copy in a buffer object, see streamArrays)
    const graphicsMod::streamArrays::Upload stream(data, vertices.size() * sizeof(OverlayVertex));
    drawOverlayArrays(static_cast<const char*>(stream.at(data)), sharp, narrowing,
                      [&] { glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size())); });
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(prevBuffer));
}

void DrawScope::drawOverlays(unsigned buffer, const std::vector<int>& firsts, const std::vector<int>& counts,
                             bool sharp, float narrowing) const
{
    if(!active_ || firsts.empty() || !buffer)
        return;
    GLint prevBuffer = 0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    drawOverlayArrays(nullptr, sharp, narrowing, [&] {
        graphicsMod::streamArrays::multiDraw(GL_TRIANGLES, firsts.data(), counts.data(),
                                             static_cast<int>(firsts.size()));
    });
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(prevBuffer));
}

template<class T_Draw>
void DrawScope::drawOverlayArrays(const char* base, bool sharp, float narrowing, const T_Draw& draw) const
{
    const Program& prog = state().prog;
    glUniform1f(prog.overlay, 1.f);
    // (sharp: along the line of equal weights without noise, for a border that keeps its edge textures on top)
    glUniform1f(prog.maskAmp, getMaskAmplitude(sharp));
    glUniform1f(prog.soft, getMaskSoftness(sharp));
    glUniform1f(prog.narrow, narrowing);
    const GLsizei stride = sizeof(OverlayVertex);
    // (a member of the first vertex: its address in the client array or its offset in the bound buffer object)
    const auto at = [base](std::size_t member) {
        return reinterpret_cast<const void*>(reinterpret_cast<std::uintptr_t>(base) + member);
    };
    glVertexPointer(2, GL_FLOAT, stride, at(offsetof(OverlayVertex, x)));
    glTexCoordPointer(2, GL_FLOAT, stride, at(offsetof(OverlayVertex, u)));
    glColorPointer(4, GL_FLOAT, stride, at(offsetof(OverlayVertex, r)));
    // (corner values on unit 1, quadratic parts and barycentric coordinates on units 2 to 5)
    const std::array<std::size_t, 5> attributes = {
      {offsetof(OverlayVertex, value), offsetof(OverlayVertex, bumpValue), offsetof(OverlayVertex, bumpBelow),
       offsetof(OverlayVertex, bumpFamily), offsetof(OverlayVertex, bumpTotal)}};
    for(unsigned i = 0; i < attributes.size(); i++)
    {
        glClientActiveTexture(GL_TEXTURE1 + i);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glTexCoordPointer(4, GL_FLOAT, stride, at(attributes[i]));
    }
    // (calm zone of the fine detail: one float per vertex)
    glClientActiveTexture(GL_TEXTURE0 + terrainDetail::CALM_UNIT);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glTexCoordPointer(1, GL_FLOAT, stride, at(offsetof(OverlayVertex, calm)));
    // (field of the mountain look: four floats per vertex)
    glClientActiveTexture(GL_TEXTURE0 + terrainMountain::ATTRIBUTE_UNIT);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glTexCoordPointer(4, GL_FLOAT, stride, at(offsetof(OverlayVertex, mount)));
    draw();
    glClientActiveTexture(GL_TEXTURE0 + terrainDetail::CALM_UNIT);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glClientActiveTexture(GL_TEXTURE0 + terrainMountain::ATTRIBUTE_UNIT);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    for(unsigned i = 0; i < attributes.size(); i++)
    {
        glClientActiveTexture(GL_TEXTURE1 + i);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    }
    glClientActiveTexture(GL_TEXTURE0);
    glUniform1f(prog.overlay, 0.f);
    glUniform1f(prog.maskAmp, MASK_AMPLITUDE);
    glUniform1f(prog.soft, MASK_SOFTNESS);
    glUniform1f(prog.narrow, 1.f);
}

} // namespace graphicsMod::terrainSurface
