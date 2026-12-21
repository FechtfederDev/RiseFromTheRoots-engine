// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "TerrainPaint.h"
#include "graphicsMod/core/MathHelpers.h"
#include <algorithm>
#include <cmath>

namespace graphicsMod::terrainPaint {

namespace {
    // BEGIN TERRAIN PAINT WEIGHTS (parsed by external benchmarks)
    // {tone, bevel, grass, pebbles, pebbleBevel, patches, toneCoarse} per terrainDetail::Kind
    constexpr std::array<Weights, terrainDetail::NUM_KINDS> WEIGHTS = {{
      {0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f},             // None
      {0.32f, 0.6f, 0.30f, 0.f, 0.f, 0.10f, 0.12f},    // Meadow
      {0.30f, 0.6f, 0.18f, 0.15f, 0.6f, 0.14f, 0.12f}, // Steppe
      {0.32f, 0.6f, 0.f, 0.30f, 0.8f, 0.18f, 0.15f},   // Dry
      {0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f},             // Rock (not assigned for now)
      {0.18f, 0.5f, 0.f, 0.08f, 0.4f, 0.08f, 0.08f},   // Sand
    }};
    // END TERRAIN PAINT WEIGHTS
    constexpr std::array<float, terrainDetail::MAX_LEVEL + 1> SOFTENING = {{0.f, 0.6f, 0.85f, 1.f}};

    // BEGIN TERRAIN PAINT LAYERS (parsed by external benchmarks)
    // Fine: half a world pixel per texel, square on the screen (y in ground pixels is sqrt(3) times the screen),
    // dabs of 1.5 to 6 world pixels; coarse: 1.5 world pixels per texel, rotated by -26.6 degrees
    constexpr std::array<terrainDetail::Layer, NUM_LAYERS> LAYERS = {{
      {{{0.5f, 0.866f}}, {{1, 0, 0, 1}}},
      {{{1.5f, 1.5f}}, {{2, -1, 1, 2}}},
    }};
    // END TERRAIN PAINT LAYERS

    constexpr math::GridHash gridHash(math::HASH_KEYS_C);

    /// Dabs of paint: soft ellipses (mostly wider than high) in random tones painted over each other, so the channel
    /// shows flat areas of one tone with soft edges between them
    std::vector<float> makeDabs(unsigned n)
    {
        std::vector<float> c(n * n, 0.5f);
        const unsigned count = n * n / 40;
        for(unsigned i = 0; i < count; i++)
        {
            const float px = gridHash.unit(i, 0, 11) * n, py = gridHash.unit(i, 1, 11) * n;
            const float rx = 3.f + 9.f * std::pow(gridHash.unit(i, 2, 11), 1.5f);
            const float ry = rx * (0.5f + 0.3f * gridHash.unit(i, 3, 11));
            const float angle = (gridHash.unit(i, 4, 11) - 0.5f) * 0.7f;
            const float tone = 0.5f + (gridHash.unit(i, 5, 11) - 0.5f) * 0.8f;
            const float ca = std::cos(angle), sa = std::sin(angle);
            const int r = static_cast<int>(std::ceil(rx)) + 1;
            for(int y = static_cast<int>(py) - r; y <= static_cast<int>(py) + r; y++)
            {
                for(int x = static_cast<int>(px) - r; x <= static_cast<int>(px) + r; x++)
                {
                    const float dx = static_cast<float>(x) + 0.5f - px, dy = static_cast<float>(y) + 0.5f - py;
                    const float u = (ca * dx + sa * dy) / rx, v = (-sa * dx + ca * dy) / ry;
                    const float q = 1.f - u * u - v * v;
                    if(q <= 0.f)
                        continue;
                    float& value = c[math::wrapIndex(y, n) * n + math::wrapIndex(x, n)];
                    value += (tone - value) * 0.85f * math::smoothstep(0.f, 0.35f, q);
                }
            }
        }
        return c;
    }

    /// Clumps of grass: groups of 4 to 9 soft brush strokes fanning out upwards (towards smaller y) from a root,
    /// dark at the root and light at the tip, drawn from back to front
    std::vector<float> makeGrass(unsigned n)
    {
        std::vector<float> c(n * n, 0.4f);
        struct Clump
        {
            float x, y;
            unsigned id;
        };
        std::vector<Clump> clumps;
        const unsigned cell = 12, cells = n / cell;
        for(unsigned cy = 0; cy < cells; cy++)
            for(unsigned cx = 0; cx < cells; cx++)
                if(gridHash.unit(cx, cy, 20) < 0.7f)
                    clumps.push_back({(static_cast<float>(cx) + gridHash.unit(cx, cy, 21)) * cell,
                                      (static_cast<float>(cy) + gridHash.unit(cx, cy, 22)) * cell, cy * cells + cx});
        std::sort(clumps.begin(), clumps.end(), [](const Clump& a, const Clump& b) { return a.y < b.y; });
        for(const Clump& clump : clumps)
        {
            const unsigned strokes = 4 + static_cast<unsigned>(gridHash.unit(clump.id, 0, 23) * 6.f);
            for(unsigned s = 0; s < strokes; s++)
            {
                const unsigned k = clump.id * 16 + s;
                const float angle = (gridHash.unit(k, 0, 24) - 0.5f) * 1.2f;
                const float length = 4.f + 5.f * gridHash.unit(k, 1, 24);
                const float width = 1.2f + 0.8f * gridHash.unit(k, 2, 24);
                const float rootX = clump.x + (gridHash.unit(k, 3, 24) - 0.5f) * 3.f;
                const float rootY = clump.y + (gridHash.unit(k, 4, 24) - 0.5f) * 1.5f;
                const float tipX = rootX + std::sin(angle) * length, tipY = rootY - std::cos(angle) * length;
                const int x0 = static_cast<int>(std::floor(std::min(rootX, tipX) - width)) - 1;
                const int x1 = static_cast<int>(std::ceil(std::max(rootX, tipX) + width)) + 1;
                const int y0 = static_cast<int>(std::floor(tipY - width)) - 1;
                const int y1 = static_cast<int>(std::ceil(rootY + width)) + 1;
                const float ex = tipX - rootX, ey = tipY - rootY, len2 = ex * ex + ey * ey;
                for(int y = y0; y <= y1; y++)
                {
                    for(int x = x0; x <= x1; x++)
                    {
                        const float px = static_cast<float>(x) + 0.5f - rootX;
                        const float py = static_cast<float>(y) + 0.5f - rootY;
                        const float t = std::clamp((px * ex + py * ey) / len2, 0.f, 1.f);
                        const float dx = px - t * ex, dy = py - t * ey;
                        const float half = 0.5f * width * (1.f - 0.6f * t);
                        const float cover = math::smoothstep(half + 0.6f, half - 0.4f, std::sqrt(dx * dx + dy * dy));
                        if(cover <= 0.f)
                            continue;
                        float& value = c[math::wrapIndex(y, n) * n + math::wrapIndex(x, n)];
                        value += (0.12f + 0.83f * t - value) * cover;
                    }
                }
            }
        }
        return c;
    }

    /// Fields of pebbles: in some cells a cluster of 5 to 14 small domes (heights 0..1)
    std::vector<float> makePebbles(unsigned n)
    {
        std::vector<float> c(n * n, 0.f);
        const unsigned cell = 32, cells = n / cell;
        for(unsigned cy = 0; cy < cells; cy++)
        {
            for(unsigned cx = 0; cx < cells; cx++)
            {
                const unsigned id = cy * cells + cx;
                if(gridHash.unit(id, 0, 30) > 0.6f)
                    continue;
                const float mx = (static_cast<float>(cx) + 0.25f + 0.5f * gridHash.unit(id, 1, 30)) * cell;
                const float my = (static_cast<float>(cy) + 0.25f + 0.5f * gridHash.unit(id, 2, 30)) * cell;
                const float spread = 6.f + 8.f * gridHash.unit(id, 3, 30);
                const unsigned count = 5 + static_cast<unsigned>(gridHash.unit(id, 4, 30) * 10.f);
                for(unsigned p = 0; p < count; p++)
                {
                    const unsigned k = id * 32 + p;
                    // (the sum of two uniforms: denser in the middle of the field)
                    const float px = mx + (gridHash.unit(k, 0, 31) + gridHash.unit(k, 1, 31) - 1.f) * spread;
                    const float py = my + (gridHash.unit(k, 2, 31) + gridHash.unit(k, 3, 31) - 1.f) * spread * 0.7f;
                    const float rx = 1.2f + 2.f * gridHash.unit(k, 4, 31), ry = rx * 0.7f;
                    const float height = 0.6f + 0.4f * gridHash.unit(k, 5, 31);
                    for(int y = static_cast<int>(py - ry) - 1; y <= static_cast<int>(py + ry) + 1; y++)
                    {
                        for(int x = static_cast<int>(px - rx) - 1; x <= static_cast<int>(px + rx) + 1; x++)
                        {
                            const float dx = (static_cast<float>(x) + 0.5f - px) / rx;
                            const float dy = (static_cast<float>(y) + 0.5f - py) / ry;
                            const float q = 1.f - dx * dx - dy * dy;
                            if(q <= 0.f)
                                continue;
                            float& value = c[math::wrapIndex(y, n) * n + math::wrapIndex(x, n)];
                            value = std::max(value, height * std::sqrt(q));
                        }
                    }
                }
            }
        }
        return c;
    }

    /// Large soft patches: value noise on 4 and 8 cells per side (wraps around), a soft threshold
    std::vector<float> makePatches(unsigned n)
    {
        std::vector<float> c(n * n);
        const auto noise = [&](float x, float y, unsigned cells, unsigned salt) {
            const float fx = x * cells / n, fy = y * cells / n;
            const auto ix = static_cast<unsigned>(fx), iy = static_cast<unsigned>(fy);
            const float tx = fx - ix, ty = fy - iy;
            const float sx = tx * tx * (3.f - 2.f * tx), sy = ty * ty * (3.f - 2.f * ty);
            const auto h = [&](unsigned a, unsigned b) { return gridHash.unit(a % cells, b % cells, salt); };
            return (h(ix, iy) * (1.f - sx) + h(ix + 1, iy) * sx) * (1.f - sy)
                   + (h(ix, iy + 1) * (1.f - sx) + h(ix + 1, iy + 1) * sx) * sy;
        };
        for(unsigned y = 0; y < n; y++)
            for(unsigned x = 0; x < n; x++)
            {
                const float v = 0.65f * noise(float(x), float(y), 4, 40) + 0.35f * noise(float(x), float(y), 8, 41);
                c[y * n + x] = math::smoothstep(0.4f, 0.65f, v);
            }
        return c;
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

float getSoftening(unsigned level)
{
    return SOFTENING[std::min(level, terrainDetail::MAX_LEVEL)];
}

std::vector<std::vector<uint8_t>> makeTexture(unsigned size)
{
    return terrainDetail::makeMipmaps({{makeDabs(size), makeGrass(size), makePebbles(size), makePatches(size)}}, size);
}

} // namespace graphicsMod::terrainPaint
