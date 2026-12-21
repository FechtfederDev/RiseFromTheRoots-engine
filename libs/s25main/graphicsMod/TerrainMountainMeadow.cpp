// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "TerrainMountainMeadow.h"
#include "Register.h"
#include "TerrainDetail.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/frame/FrameContext.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>
#include <numeric>

namespace graphicsMod::terrainMountainMeadow {
namespace reg = graphicsMod::reg;

namespace {
    // BEGIN TERRAIN MOUNTAIN MEADOW PARAMS (parsed by external benchmarks)
    // {relief, moss, source, soft} per level 1 to 3
    const std::array<Params, 3> PARAMS = {{
      {0.22f, 0.3f, 0.2f, 0.05f},
      {0.36f, 0.5f, 0.08f, 0.04f},
      {0.5f, 0.7f, 0.f, 0.035f},
    }};
    // END TERRAIN MOUNTAIN MEADOW PARAMS

    // Edge length of the plates and patches per size level, relative to level 0 (the plates of about 13 ground pixels
    // become about 10, 7 and 5; the joints keep their width in pixels, so the finer levels stay crisp and not noisy)
    constexpr std::array<float, MAX_SIZE + 1> SIZE_FACTORS = {{1.f, 0.75f, 0.55f, 0.4f}};

    // Lattices of the lookups (rotated against the map axes and against each other)
    constexpr std::array<int, 4> LATTICE_FINE = {{3, 1, -1, 3}};
    constexpr std::array<int, 4> LATTICE_COARSE = {{2, -1, 1, 2}};
    // Plates: shift of the feature points within their cell, warp of the borders (cells per side, amplitude in
    // texels), width of the bevel and of the dark joint (texels), step and gain of the slope towards the light
    constexpr float JITTER = 0.6f;
    constexpr unsigned WARP_CELLS = 9, WARP_FINE_CELLS = 31;
    constexpr float WARP_TEXELS = 6.f, WARP_FINE_TEXELS = 1.6f;
    constexpr float BEVEL_TEXELS = 5.f, JOINT_TEXELS = 1.4f;
    constexpr float SLOPE_STEP = 1.5f, SLOPE_GAIN = 2.6f;
    // Grass: reach of the joints (texels), cells of the patches
    constexpr float JOINT_REACH = 7.f;
    constexpr unsigned PATCH_CELLS = 6, PATCH_FINE_CELLS = 15;
    // Plates of several cells (groups per side; within a group only a fine crack), grain of the rock (cells per side)
    constexpr unsigned GROUPS_PER_SIDE = 10;
    constexpr float CRACK_DEPTH = 0.4f;
    constexpr unsigned GRAIN_COARSE_CELLS = 32, GRAIN_CELLS = 96, GRAIN_FINE_CELLS = 192;

    struct Uniforms
    {
        unsigned program = 0;
        GLint on = -1, param = -1, share = -1, grass = -1, warm = -1, cool = -1, texture = -1, uv0 = -1, uv1 = -1;
    };
    struct State
    {
        gl::Texture texture;
        unsigned textureSizeLevel = 0; ///< size level the texture was made for
        Uniforms uniforms;
    };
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
        s.texture.reset();
        s.textureSizeLevel = 0;
        s.uniforms = Uniforms{};
    }

    constexpr math::GridHash gridHash(math::HASH_KEYS_B);

    uint32_t wrapCell(long v, unsigned cells)
    {
        const auto c = static_cast<long>(cells);
        return static_cast<uint32_t>(((v % c) + c) % c);
    }

    /// Value noise in [-1, 1] at texel (x, y) of a texture of `size`, `cells` per side (repeats with the texture)
    float valueNoise(float x, float y, unsigned size, unsigned cells, uint32_t seed)
    {
        x *= static_cast<float>(cells) / static_cast<float>(size);
        y *= static_cast<float>(cells) / static_cast<float>(size);
        const float fx = std::floor(x), fy = std::floor(y);
        const uint32_t x0 = wrapCell(static_cast<long>(fx), cells), y0 = wrapCell(static_cast<long>(fy), cells);
        const uint32_t x1 = wrapCell(static_cast<long>(fx) + 1, cells), y1 = wrapCell(static_cast<long>(fy) + 1, cells);
        const auto fade = [](float t) { return t * t * t * (t * (t * 6.f - 15.f) + 10.f); };
        const float u = fade(x - fx), v = fade(y - fy);
        const float a = gridHash.unit(x0, y0, seed) + (gridHash.unit(x1, y0, seed) - gridHash.unit(x0, y0, seed)) * u;
        const float b = gridHash.unit(x0, y1, seed) + (gridHash.unit(x1, y1, seed) - gridHash.unit(x0, y1, seed)) * u;
        return 2.f * (a + (b - a) * v) - 1.f;
    }

    /// Values mapped to their rank in [0, 1] (uniform distribution, the order stays)
    void equalize(std::vector<float>& values)
    {
        std::vector<uint32_t> order(values.size());
        std::iota(order.begin(), order.end(), 0u);
        std::stable_sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return values[a] < values[b]; });
        const float last = static_cast<float>(std::max<size_t>(values.size(), 2u) - 1u);
        for(size_t i = 0; i < order.size(); i++)
            values[order[i]] = static_cast<float>(i) / last;
    }

    /// Bilinear sample of a tileable field of size x size
    float sampleWrapped(const std::vector<float>& field, unsigned size, float x, float y)
    {
        const float fx = std::floor(x), fy = std::floor(y);
        const float tx = x - fx, ty = y - fy;
        const auto at = [&](long cx, long cy) {
            return field[static_cast<size_t>(wrapCell(cy, size)) * size + wrapCell(cx, size)];
        };
        const auto ix = static_cast<long>(fx), iy = static_cast<long>(fy);
        const float a = at(ix, iy) + (at(ix + 1, iy) - at(ix, iy)) * tx;
        const float b = at(ix, iy + 1) + (at(ix + 1, iy + 1) - at(ix, iy + 1)) * tx;
        return a + (b - a) * ty;
    }

    gl::Texture createTexture(unsigned sizeLevel)
    {
        const auto levels = makeTexture(TEXTURE_SIZE, sizeLevel);
        gl::Texture texture;
        texture.create();
        GLint prev = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
        glBindTexture(GL_TEXTURE_2D, texture.get());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(levels.size() - 1));
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        for(unsigned l = 0; l < levels.size(); l++)
        {
            const auto n = static_cast<GLsizei>(std::max(TEXTURE_SIZE >> l, 1u));
            glTexImage2D(GL_TEXTURE_2D, static_cast<GLint>(l), GL_RGBA8, n, n, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                         levels[l].data());
        }
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prev));
        return texture;
    }

    std::array<float, 4> uvMatrix(const std::array<int, 4>& lattice, float texelPx,
                                  const std::array<float, 2>& periodPx)
    {
        // As terrainSnow::getNoiseUv: uv = B * (p / period * cells), whole cells over one period of the map
        const float scale = std::sqrt(static_cast<float>(lattice[0] * lattice[3] - lattice[1] * lattice[2]));
        std::array<float, 2> perPx;
        for(unsigned i = 0; i < 2; i++)
        {
            const float cells =
              std::max(1.f, std::round(periodPx[i] / (scale * texelPx * static_cast<float>(TEXTURE_SIZE))));
            perPx[i] = periodPx[i] > 0.f ? cells / periodPx[i] : 0.f;
        }
        return {{lattice[0] * perPx[0], lattice[1] * perPx[1], lattice[2] * perPx[0], lattice[3] * perPx[1]}};
    }

    const graphicsMod::glsl::Source GLSL("terrain/TerrainMountainMeadow.glsl");
} // namespace

static_assert(static_cast<int>(MAX_LEVEL) == reg::entry(reg::Key::terrain_mountain_meadow).maxValue);
void setLevel(unsigned level)
{
    reg::set(reg::Key::terrain_mountain_meadow, static_cast<int>(std::min(level, MAX_LEVEL)));
}

unsigned getLevel()
{
    return static_cast<unsigned>(reg::value(reg::Key::terrain_mountain_meadow));
}

static_assert(static_cast<int>(MAX_SIZE) == reg::entry(reg::Key::terrain_mountain_meadow_size).maxValue);
void setSizeLevel(unsigned level)
{
    reg::set(reg::Key::terrain_mountain_meadow_size, static_cast<int>(std::min(level, MAX_SIZE)));
}

unsigned getSizeLevel()
{
    return static_cast<unsigned>(reg::value(reg::Key::terrain_mountain_meadow_size));
}

float sizeFactor(unsigned sizeLevel)
{
    return SIZE_FACTORS[std::min(sizeLevel, MAX_SIZE)];
}

bool isOn()
{
    return static_cast<unsigned>(reg::value(reg::Key::terrain_mountain_meadow)) > 0;
}

Params getParams(unsigned level)
{
    if(level == 0)
        return {0.f, 0.f, 1.f, 0.f};
    return PARAMS[std::min(level, MAX_LEVEL) - 1];
}

std::optional<Palette> makePalette(const std::vector<uint8_t>& rgba)
{
    std::array<std::array<double, 3>, 4> sum{};
    std::array<size_t, 4> count{};
    for(size_t i = 0; i + 3 < rgba.size(); i += 4)
    {
        if(rgba[i + 3] == 0)
            continue;
        const int r = rgba[i], g = rgba[i + 1], b = rgba[i + 2];
        // 0 grass, 1 warm rock, 2 cool rock; 3 all
        const unsigned kind = (g > r + 12 && g > b + 40) ? 0u : (b >= r ? 2u : 1u);
        for(const unsigned k : {kind, 3u})
        {
            sum[k][0] += r;
            sum[k][1] += g;
            sum[k][2] += b;
            count[k]++;
        }
    }
    if(!count[3])
        return std::nullopt;
    const auto mean = [&](unsigned k) {
        const unsigned m = count[k] ? k : 3u;
        return std::array<float, 3>{{static_cast<float>(sum[m][0] / count[m] / 255.),
                                     static_cast<float>(sum[m][1] / count[m] / 255.),
                                     static_cast<float>(sum[m][2] / count[m] / 255.)}};
    };
    Palette p;
    p.grass = mean(0);
    p.warm = mean(1);
    p.cool = mean(2);
    p.grassShare = static_cast<float>(count[0]) / static_cast<float>(count[3]);
    const size_t rock = count[1] + count[2];
    p.coolShare = rock ? static_cast<float>(count[2]) / static_cast<float>(rock) : 0.f;
    return p;
}

std::optional<Palette> readPalette(unsigned texture)
{
    if(!texture)
        return std::nullopt;
    GLint prevTexture = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTexture);
    glBindTexture(GL_TEXTURE_2D, texture);
    GLint width = 0, height = 0;
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &height);
    std::optional<Palette> palette;
    if(width > 0 && height > 0)
    {
        std::vector<uint8_t> pixels(static_cast<size_t>(width) * height * 4);
        GLint prevAlign = 4;
        glGetIntegerv(GL_PACK_ALIGNMENT, &prevAlign);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        glPixelStorei(GL_PACK_ALIGNMENT, prevAlign);
        palette = makePalette(pixels);
    }
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevTexture));
    return palette;
}

bool isMeadowTerrain(bool winter, unsigned landscapeS2Id, uint8_t s2Id)
{
    return !winter && landscapeS2Id == 0 && s2Id == 0x12;
}

std::vector<std::vector<uint8_t>> makeTexture(unsigned size, unsigned sizeLevel)
{
    // Size of the plates and patches: the number of cells per side grows with 1 / factor (the same pattern, finer);
    // the borders of the plates warp by the same share of a cell, the bevel and the reach of the grass at the joints
    // shrink with the root only (the plates stay readable as plates, the joints keep their width in pixels)
    const float f = sizeFactor(sizeLevel);
    const auto cellsFor = [&](unsigned cells) {
        return std::max(1u, static_cast<unsigned>(std::lround(static_cast<float>(cells) / f)));
    };
    const unsigned PLATES_PER_SIDE = cellsFor(terrainMountainMeadow::PLATES_PER_SIDE);
    const unsigned GROUPS_PER_SIDE = cellsFor(::graphicsMod::terrainMountainMeadow::GROUPS_PER_SIDE);
    const unsigned WARP_CELLS = cellsFor(::graphicsMod::terrainMountainMeadow::WARP_CELLS);
    const unsigned PATCH_CELLS = cellsFor(::graphicsMod::terrainMountainMeadow::PATCH_CELLS);
    const unsigned PATCH_FINE_CELLS = cellsFor(::graphicsMod::terrainMountainMeadow::PATCH_FINE_CELLS);
    const unsigned NOISE_CELLS = cellsFor(5u), NOISE_FINE_CELLS = cellsFor(13u);
    const float WARP_TEXELS = ::graphicsMod::terrainMountainMeadow::WARP_TEXELS * f;
    const float BEVEL_TEXELS = ::graphicsMod::terrainMountainMeadow::BEVEL_TEXELS * std::sqrt(f);
    const float JOINT_REACH = ::graphicsMod::terrainMountainMeadow::JOINT_REACH * std::sqrt(f);
    const size_t n = static_cast<size_t>(size) * size;
    const float cellTexels = static_cast<float>(size) / static_cast<float>(PLATES_PER_SIDE);
    // Feature point of each plate (in texels)
    std::vector<std::array<float, 2>> points(static_cast<size_t>(PLATES_PER_SIDE) * PLATES_PER_SIDE);
    for(unsigned j = 0; j < PLATES_PER_SIDE; j++)
        for(unsigned i = 0; i < PLATES_PER_SIDE; i++)
            points[j * PLATES_PER_SIDE + i] = {
              {(static_cast<float>(i) + 0.5f * (1.f - JITTER) + JITTER * gridHash.unit(i, j, 21u)) * cellTexels,
               (static_cast<float>(j) + 0.5f * (1.f - JITTER) + JITTER * gridHash.unit(i, j, 22u)) * cellTexels}};
    // Group of each cell (the nearest of the jittered group points, across the wrap): plates of different size
    const float groupTexels = static_cast<float>(size) / static_cast<float>(GROUPS_PER_SIDE);
    std::vector<std::array<float, 2>> groupPoints(static_cast<size_t>(GROUPS_PER_SIDE) * GROUPS_PER_SIDE);
    for(unsigned j = 0; j < GROUPS_PER_SIDE; j++)
        for(unsigned i = 0; i < GROUPS_PER_SIDE; i++)
            groupPoints[j * GROUPS_PER_SIDE + i] = {{(static_cast<float>(i) + gridHash.unit(i, j, 23u)) * groupTexels,
                                                     (static_cast<float>(j) + gridHash.unit(i, j, 24u)) * groupTexels}};
    const float fsize = static_cast<float>(size);
    const auto wrapNear = [&](float v, float ref) { return v + fsize * std::round((ref - v) / fsize); };
    std::vector<uint32_t> groupOf(points.size());
    for(size_t c = 0; c < points.size(); c++)
    {
        float best = 1e9f;
        for(size_t g = 0; g < groupPoints.size(); g++)
        {
            const float d = std::hypot(wrapNear(groupPoints[g][0], points[c][0]) - points[c][0],
                                       wrapNear(groupPoints[g][1], points[c][1]) - points[c][1]);
            if(d < best)
            {
                best = d;
                groupOf[c] = static_cast<uint32_t>(g);
            }
        }
    }
    std::vector<float> tone(n), height(n), edge(n), crack(n), plateLight(n);
    for(unsigned y = 0; y < size; y++)
    {
        for(unsigned x = 0; x < size; x++)
        {
            const size_t i = static_cast<size_t>(y) * size + x;
            const float px = static_cast<float>(x) + 0.5f, py = static_cast<float>(y) + 0.5f;
            // (warped position: irregular borders of the plates)
            const float qx = px + WARP_TEXELS * valueNoise(px, py, size, WARP_CELLS, 11u)
                             + WARP_FINE_TEXELS * valueNoise(px, py, size, WARP_FINE_CELLS, 13u);
            const float qy = py + WARP_TEXELS * valueNoise(px, py, size, WARP_CELLS, 12u)
                             + WARP_FINE_TEXELS * valueNoise(px, py, size, WARP_FINE_CELLS, 14u);
            const auto cx = static_cast<long>(std::floor(qx / cellTexels)),
                       cy = static_cast<long>(std::floor(qy / cellTexels));
            // Distances to the nearest cell points; per cell the group decides between joint and crack
            std::array<float, 25> dist{};
            std::array<uint32_t, 25> ids{};
            unsigned k = 0, nearest = 0;
            for(long dy = -2; dy <= 2; dy++)
            {
                for(long dx = -2; dx <= 2; dx++, k++)
                {
                    const uint32_t ci = wrapCell(cx + dx, PLATES_PER_SIDE), cj = wrapCell(cy + dy, PLATES_PER_SIDE);
                    const auto& p = points[cj * PLATES_PER_SIDE + ci];
                    // (the point of the neighbour cell as seen from here, across the wrap)
                    const float ox = p[0] + static_cast<float>((cx + dx) - static_cast<long>(ci)) * cellTexels;
                    const float oy = p[1] + static_cast<float>((cy + dy) - static_cast<long>(cj)) * cellTexels;
                    dist[k] = std::hypot(qx - ox, qy - oy);
                    ids[k] = cj * PLATES_PER_SIDE + ci;
                    if(dist[k] < dist[nearest])
                        nearest = k;
                }
            }
            const uint32_t group = groupOf[ids[nearest]];
            float otherCell = 1e9f, otherGroup = 1e9f;
            for(unsigned m = 0; m < dist.size(); m++)
            {
                if(m == nearest)
                    continue;
                otherCell = std::min(otherCell, dist[m]);
                if(groupOf[ids[m]] != group)
                    otherGroup = std::min(otherGroup, dist[m]);
            }
            const float e = 0.5f * (otherGroup - dist[nearest]);
            edge[i] = e;
            crack[i] = 0.5f * (otherCell - dist[nearest]);
            tone[i] = gridHash.unit(group, 7u, 31u);
            plateLight[i] = gridHash.unit(group, 9u, 32u) - 0.5f;
            // Height: a bevel from the joint to the top, the plate a little tilted, fine bumps, a dent at the cracks
            const auto& gp = groupPoints[group];
            const float tiltX = gridHash.unit(group, 3u, 33u) - 0.5f, tiltY = gridHash.unit(group, 5u, 34u) - 0.5f;
            const float tilt =
              0.6f * (tiltX * (qx - wrapNear(gp[0], qx)) + tiltY * (qy - wrapNear(gp[1], qy))) / groupTexels;
            const float bumps =
              0.12f * valueNoise(px, py, size, 64u, 35u) + 0.06f * valueNoise(px, py, size, 128u, 36u);
            const float bevel = math::smoothstep(0.f, BEVEL_TEXELS, e);
            const float dent = CRACK_DEPTH * (1.f - math::smoothstep(0.f, 2.f, crack[i]));
            height[i] = bevel * (1.f + tilt + bumps - dent);
        }
    }
    // The sun on the ground in texels of the fine lattice
    const std::array<float, 2> sun = frame::getSunOnGround();
    const float lx0 = (LATTICE_FINE[0] * sun[0]) + (LATTICE_FINE[1] * sun[1]);
    const float ly0 = (LATTICE_FINE[2] * sun[0]) + (LATTICE_FINE[3] * sun[1]);
    const float ll = std::hypot(lx0, ly0);
    const float lx = lx0 / ll, ly = ly0 / ll;
    std::array<std::vector<float>, 4> ch;
    for(auto& c : ch)
        c.resize(n);
    double reliefSum = 0.;
    for(unsigned y = 0; y < size; y++)
    {
        for(unsigned x = 0; x < size; x++)
        {
            const size_t i = static_cast<size_t>(y) * size + x;
            const float fx = static_cast<float>(x), fy = static_cast<float>(y);
            // Lit where the ground rises away from the light
            const float away = sampleWrapped(height, size, fx - SLOPE_STEP * lx, fy - SLOPE_STEP * ly);
            const float toward = sampleWrapped(height, size, fx + SLOPE_STEP * lx, fy + SLOPE_STEP * ly);
            const float lit = std::clamp(SLOPE_GAIN * (away - toward) / (2.f * SLOPE_STEP), -1.f, 1.f);
            const float joint = 1.f - math::smoothstep(0.3f, JOINT_TEXELS, edge[i]);
            const float crackLine = 1.f - math::smoothstep(0.2f, 0.9f, crack[i]);
            const float grain = 0.1f * valueNoise(fx + 0.5f, fy + 0.5f, size, GRAIN_COARSE_CELLS, 39u)
                                + 0.2f * valueNoise(fx + 0.5f, fy + 0.5f, size, GRAIN_CELLS, 37u)
                                + 0.12f * valueNoise(fx + 0.5f, fy + 0.5f, size, GRAIN_FINE_CELLS, 38u);
            const float relief =
              0.4f * lit + 0.22f * plateLight[i] - 0.45f * joint - 0.22f * crackLine * (1.f - joint) + grain;
            ch[1][i] = relief;
            reliefSum += relief;
            ch[0][i] = tone[i];
            const float px = fx + 0.5f, py = fy + 0.5f;
            const float jointNear = 1.f - math::smoothstep(0.f, JOINT_REACH, edge[i]);
            const float patches = 0.6f * valueNoise(px, py, size, PATCH_CELLS, 41u)
                                  + 0.4f * valueNoise(px, py, size, PATCH_FINE_CELLS, 42u);
            ch[2][i] = 0.3f * jointNear + 0.7f * (0.5f + 0.5f * patches);
            ch[3][i] = 0.65f * valueNoise(px, py, size, NOISE_CELLS, 43u)
                       + 0.35f * valueNoise(px, py, size, NOISE_FINE_CELLS, 44u);
        }
    }
    // Relief with the mean 0.5 (the brightness of the rock stays), the priority and the noise uniform
    const auto mean = static_cast<float>(reliefSum / static_cast<double>(n));
    for(auto& v : ch[1])
        v = std::clamp(0.5f + (v - mean), 0.f, 1.f);
    equalize(ch[2]);
    equalize(ch[3]);
    return terrainDetail::makeMipmaps(ch, size);
}

std::array<float, 4> getUv(unsigned lookup, const std::array<float, 2>& periodPx)
{
    return lookup == 0 ? uvMatrix(LATTICE_FINE, TEXEL_PX, periodPx) :
                         uvMatrix(LATTICE_COARSE, COARSE_TEXEL_PX, periodPx);
}

const char* getGlsl()
{
    return GLSL;
}

bool apply(unsigned program, const Palette* palette, const std::array<float, 2>& periodPx)
{
    State& s = state();
    Uniforms& u = s.uniforms;
    if(u.program != program)
    {
        u = Uniforms{};
        u.program = program;
        const auto loc = [&](const char* name) { return glGetUniformLocation(program, name); };
        u.on = loc("uMeadowOn");
        u.param = loc("uMeadowP");
        u.share = loc("uMeadowShare");
        u.grass = loc("uMeadowGrass");
        u.warm = loc("uMeadowWarm");
        u.cool = loc("uMeadowCool");
        u.texture = loc("uMeadowTex");
        u.uv0 = loc("uMeadowUv0");
        u.uv1 = loc("uMeadowUv1");
    }
    if(u.on < 0)
        return false;
    if(!isOn() || !palette)
    {
        glUniform1f(u.on, 0.f);
        return false;
    }
    glUniform1f(u.on, static_cast<float>(getLevel()));
    const Params p = getParams(getLevel());
    glUniform4f(u.param, p.relief, p.moss, p.source, p.soft);
    glUniform4f(u.share, 1.f - palette->grassShare, palette->coolShare, 0.f, 0.f);
    glUniform3fv(u.grass, 1, palette->grass.data());
    glUniform3fv(u.warm, 1, palette->warm.data());
    glUniform3fv(u.cool, 1, palette->cool.data());
    if(s.texture.isValid() && s.textureSizeLevel != getSizeLevel())
    {
        // (size changed while playing: the texture is made again once)
        s.texture.reset();
    }
    if(!s.texture.isValid())
    {
        s.texture = createTexture(getSizeLevel());
        s.textureSizeLevel = getSizeLevel();
    }
    GLint active = GL_TEXTURE0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    glActiveTexture(GL_TEXTURE0 + TEXTURE_UNIT);
    glBindTexture(GL_TEXTURE_2D, s.texture.get());
    glActiveTexture(static_cast<GLenum>(active));
    glUniform1i(u.texture, static_cast<GLint>(TEXTURE_UNIT));
    glUniform4fv(u.uv0, 1, getUv(0, periodPx).data());
    glUniform4fv(u.uv1, 1, getUv(1, periodPx).data());
    return true;
}

} // namespace graphicsMod::terrainMountainMeadow
