// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "TerrainMatte.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/frame/FrameContext.h"
#include <algorithm>
#include <cmath>

namespace graphicsMod::terrainMatte {

namespace {
    // BEGIN TERRAIN MATTE WEIGHTS (parsed by external benchmarks)
    // {gaps, gapsFine, clumps, sparse, tone, grain, zoomSoft} per terrainDetail::Kind; the sand (beach, desert) keeps
    // a clean look: no matte terms, a third of the grain, the dithering softened zoomed in as before
    constexpr std::array<Weights, terrainDetail::NUM_KINDS> WEIGHTS = {{
      {0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 1.f},         // None
      {4.0f, 4.0f, 0.30f, 0.12f, 0.10f, 1.f, 0.f}, // Meadow
      {3.4f, 3.4f, 0.10f, 0.25f, 0.10f, 1.f, 0.f}, // Steppe
      {2.4f, 2.4f, 0.f, 0.12f, 0.06f, 1.f, 0.f},   // Dry
      {0.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f},         // Rock (not assigned for now)
      {0.f, 0.f, 0.f, 0.f, 0.f, 0.3f, 1.f},        // Sand
    }};
    // END TERRAIN MATTE WEIGHTS

    // BEGIN TERRAIN MATTE LAYERS (parsed by external benchmarks)
    // Clumps: about half a world pixel per texel (one screen pixel at zoom 2; not exactly half, at zoom 3 two texels
    // would span three screen pixels, a period of the texels of the original texture: steps measured), not rotated;
    // fine: a third of a world pixel per texel (one screen pixel at zoom 3), rotated by 18.4 degrees, only the micro
    // gaps. Both square on the screen (y in ground pixels is sqrt(3) times the screen): a texel isotropic on the ground
    // would be filtered by the mipmaps along y, and the micro gaps lost their sharpness (first try)
    constexpr std::array<terrainDetail::Layer, NUM_LAYERS> LAYERS = {{
      {{{0.47f, 0.8141f}}, {{1, 0, 0, 1}}},
      {{{0.34f, 0.5889f}}, {{3, 1, -1, 3}}},
    }};
    // END TERRAIN MATTE LAYERS
    // Luminance neutral (0.299 r + 0.587 g + 0.114 b = 0): dry is warmer (more red, less blue), fresh the other way
    constexpr std::array<float, 3> DRY_TINT = {{0.6f, -0.05f, -1.3f}};

    // Micro gaps: share of the dark and the light side of the noise (dark gaps between blades four times stronger)
    constexpr float GAP_DARK = 1.f;
    constexpr float GAP_LIGHT = 0.25f;

    constexpr math::GridHash gridHash(math::HASH_KEYS_A);

    /// Micro gaps: white noise (a sum of three hashes, close to normal), normalized, then the dark side kept and the
    /// light side weakened: dark gaps between blades and grains, light tips (0.5 .. 0.8125, mean about 0.70)
    std::vector<float> makeGaps(unsigned n)
    {
        std::vector<float> w(n * n);
        for(unsigned y = 0; y < n; y++)
            for(unsigned x = 0; x < n; x++)
                w[y * n + x] = gridHash.unit(x, y, 1) + gridHash.unit(x, y, 2) + gridHash.unit(x, y, 3) - 1.5f;
        double sq = 0.;
        for(const float v : w)
            sq += static_cast<double>(v) * v;
        const auto sd = static_cast<float>(std::sqrt(sq / static_cast<double>(w.size())));
        for(float& v : w)
        {
            const float z = std::clamp(v / std::max(sd, 1e-6f), -2.5f, 2.5f) / 2.5f;
            v = 0.75f + 0.25f * (z < 0.f ? GAP_DARK * z : GAP_LIGHT * z);
        }
        return w;
    }

    /// Parameters of a channel of clumps
    struct ClumpSet
    {
        unsigned cell; ///< size of a cell of the jittered grid (texels), at most one clump per cell
        float share;   ///< share of cells with a clump (more where the density field is high)
        unsigned bladesMin, bladesMax;
        float heightMin, heightMax; ///< height of a blade (texels)
        float dry;                  ///< mean tone of the clumps (-1 fresh .. 1 dry)
        unsigned salt;
    };
    constexpr ClumpSet DENSE = {9, 0.9f, 4, 9, 2.5f, 7.f, -0.1f, 100};
    constexpr ClumpSet SPARSE = {20, 0.55f, 3, 6, 4.f, 10.f, 0.5f, 200};
    // Brightness of the ground between the clumps, darkening at the foot of a shadow, of a blade at the root and the
    // tip, brighter on blades leaning towards the light
    constexpr float GROUND = 0.40f;
    constexpr float SHADOW = 0.6f;
    constexpr float BLADE_ROOT = 0.28f;
    constexpr float BLADE_TIP = 0.72f;
    constexpr float LEAN_LIGHT = 0.12f;

    /// Smooth density field (value noise on a coarse grid with a whole number of cells per texture, 0..1): clumps
    /// denser in some places, sparse in others
    float density(float x, float y, unsigned n, unsigned salt)
    {
        constexpr unsigned CELLS = 8;
        const float s = static_cast<float>(CELLS) / static_cast<float>(n);
        const float gx = x * s, gy = y * s;
        const int ix = static_cast<int>(std::floor(gx)), iy = static_cast<int>(std::floor(gy));
        float fx = gx - static_cast<float>(ix), fy = gy - static_cast<float>(iy);
        fx = fx * fx * (3.f - 2.f * fx);
        fy = fy * fy * (3.f - 2.f * fy);
        const auto at = [&](int cx, int cy) {
            return gridHash.unit(math::wrapIndex(cx, CELLS), math::wrapIndex(cy, CELLS), salt);
        };
        const float a = at(ix, iy) + (at(ix + 1, iy) - at(ix, iy)) * fx;
        const float b = at(ix, iy + 1) + (at(ix + 1, iy + 1) - at(ix, iy + 1)) * fx;
        return a + (b - a) * fy;
    }

    /// Clumps of grass: groups of blades fanning upwards from a common root (towards smaller y), dark at the root and
    /// lighter to the tip, on a darker ground with the short shadows of the blades cast away from the sun; drawn from
    /// back (small y) to front. Brightness into light, the tone of each clump (0.5 neutral) into tone where it covers.
    void makeClumps(unsigned n, const ClumpSet& set, std::vector<float>& light, std::vector<float>& tone)
    {
        struct Clump
        {
            float x, y, tone;
            unsigned id;
        };
        std::vector<Clump> clumps;
        const unsigned cells = n / set.cell;
        const auto cell = static_cast<float>(set.cell);
        for(unsigned cy = 0; cy < cells; cy++)
            for(unsigned cx = 0; cx < cells; cx++)
            {
                const float x = (static_cast<float>(cx) + gridHash.unit(cx, cy, set.salt + 1)) * cell;
                const float y = (static_cast<float>(cy) + gridHash.unit(cx, cy, set.salt + 2)) * cell;
                if(gridHash.unit(cx, cy, set.salt) > set.share * (0.45f + 1.1f * density(x, y, n, set.salt + 3)))
                    continue;
                const float t = std::clamp(set.dry + 1.2f * (gridHash.unit(cx, cy, set.salt + 4) - 0.5f), -1.f, 1.f);
                clumps.push_back({x, y, t, cy * cells + cx});
            }
        std::sort(clumps.begin(), clumps.end(), [](const Clump& a, const Clump& b) { return a.y < b.y; });
        struct Blade
        {
            float x, y, height, lean;
        };
        const auto bladesOf = [&](const Clump& c) {
            std::vector<Blade> blades;
            const unsigned k = set.bladesMin
                               + static_cast<unsigned>(gridHash.unit(c.id, 0, set.salt + 5)
                                                       * static_cast<float>(set.bladesMax - set.bladesMin + 1));
            for(unsigned i = 0; i < k; i++)
            {
                const float fan = k > 1 ? static_cast<float>(i) / static_cast<float>(k - 1) - 0.5f : 0.f;
                const float h =
                  set.heightMin + (set.heightMax - set.heightMin) * gridHash.unit(c.id, 10 + i, set.salt + 6);
                const float lean = 0.8f * fan + 0.25f * (gridHash.unit(c.id, 30 + i, set.salt + 7) - 0.5f);
                const float dx = 2.5f * (gridHash.unit(c.id, 50 + i, set.salt + 8) - 0.5f);
                blades.push_back({c.x + dx, c.y + 0.6f * (gridHash.unit(c.id, 70 + i, set.salt + 9) - 0.5f), h, lean});
            }
            return blades;
        };
        // Shadows on the ground: the point s texels up a blade casts to its foot plus (x, -y) * s of the sun
        const graphicsMod::frame::Sun sun = graphicsMod::frame::getSun();
        std::vector<float> shadow(n * n, 0.f);
        for(const Clump& c : clumps)
            for(const Blade& b : bladesOf(c))
            {
                const int steps = static_cast<int>(std::ceil(b.height));
                for(int s = 1; s <= steps; s++)
                {
                    const float fs = std::min(static_cast<float>(s), b.height);
                    const float x = b.x + b.lean * fs + sun.x * fs, y = b.y - sun.y * fs;
                    const int x0 = static_cast<int>(std::floor(x)), y0 = static_cast<int>(std::floor(y));
                    const float fx = x - static_cast<float>(x0), fy = y - static_cast<float>(y0);
                    const float v = 1.f - 0.5f * fs / b.height;
                    const auto put = [&](int px, int py, float wgt) {
                        float& d = shadow[math::wrapIndex(py, n) * n + math::wrapIndex(px, n)];
                        d = std::max(d, v * wgt);
                    };
                    put(x0, y0, (1.f - fx) * (1.f - fy));
                    put(x0 + 1, y0, fx * (1.f - fy));
                    put(x0, y0 + 1, (1.f - fx) * fy);
                    put(x0 + 1, y0 + 1, fx * fy);
                }
            }
        for(unsigned i = 0; i < n * n; i++)
            light[i] = GROUND * (1.f - SHADOW * std::min(shadow[i], 1.f));
        // Blades from back to front
        for(const Clump& c : clumps)
            for(const Blade& b : bladesOf(c))
            {
                const int steps = static_cast<int>(std::ceil(b.height));
                for(int s = 0; s <= steps; s++)
                {
                    const float t = std::min(static_cast<float>(s) / b.height, 1.f);
                    const float value =
                      std::clamp(BLADE_ROOT + (BLADE_TIP - BLADE_ROOT) * t - LEAN_LIGHT * b.lean, 0.f, 1.f);
                    const float cover = 1.f - 0.3f * t;
                    const float x = b.x + b.lean * static_cast<float>(s);
                    const int x0 = static_cast<int>(std::floor(x));
                    const float fx = x - static_cast<float>(x0);
                    const unsigned row = math::wrapIndex(static_cast<int>(std::floor(b.y)) - s, n);
                    const float tv = 0.5f + 0.4f * c.tone;
                    for(const auto& [col, wgt] : {std::pair<int, float>{x0, 1.f - fx}, {x0 + 1, fx}})
                    {
                        const unsigned i = row * n + math::wrapIndex(col, n);
                        light[i] += (value - light[i]) * cover * wgt;
                        tone[i] += (tv - tone[i]) * cover * wgt;
                    }
                }
            }
    }
} // namespace

const Weights& getWeights(terrainDetail::Kind kind)
{
    return WEIGHTS[std::min(static_cast<unsigned>(kind), terrainDetail::NUM_KINDS - 1)];
}

const std::array<terrainDetail::Layer, NUM_LAYERS>& getLayers()
{
    return LAYERS;
}

const std::array<float, 3>& getDryTint()
{
    return DRY_TINT;
}

std::vector<std::vector<uint8_t>> makeTexture(unsigned size)
{
    std::vector<float> dense(size * size), sparse(size * size), tone(size * size, 0.5f);
    makeClumps(size, DENSE, dense, tone);
    makeClumps(size, SPARSE, sparse, tone);
    return terrainDetail::makeMipmaps({{makeGaps(size), dense, sparse, tone}}, size);
}

} // namespace graphicsMod::terrainMatte
