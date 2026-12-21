// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "WorldNoise.h"
#include "Glsl.h"
#include "MathHelpers.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace graphicsMod::worldNoise {

namespace {
    const graphicsMod::glsl::Source GLSL("core/glsl/WorldNoise.glsl");
} // namespace

const char* getGlsl()
{
    return GLSL;
}

std::array<float, 2> getBase(float cellSize, const std::array<float, 2>& rotation, const std::array<float, 2>& periodPx)
{
    const float n = std::max(1.f, rotation[0] * rotation[0] + rotation[1] * rotation[1]);
    std::array<float, 2> base;
    for(unsigned i = 0; i < 2; i++)
        base[i] = n * std::max(1.f, std::round(periodPx[i] / (cellSize * std::sqrt(n))));
    return base;
}

float getCellPx(const std::array<float, 2>& rotation, const std::array<float, 2>& base,
                const std::array<float, 2>& periodPx)
{
    const float n = std::max(1.f, rotation[0] * rotation[0] + rotation[1] * rotation[1]);
    return std::sqrt(n) * periodPx[0] / base[0];
}

namespace {
    struct Gradient
    {
        float x, y;
    };
    Gradient gradient(float cx, float cy, const std::array<float, 2>& base)
    {
        cx -= base[0] * std::floor((cx + 0.5f) * (1.f / base[0]));
        cy -= base[1] * std::floor((cy + 0.5f) * (1.f / base[1]));
        const float a = 6.2831853f * math::hashCell(cx, cy);
        return {std::cos(a), std::sin(a)};
    }
    /// The value at the lattice cell (ix, iy) and the position f in it, the four gradients given
    float cellValue(const Gradient (&g)[4], float fx, float fy)
    {
        const float va = g[0].x * fx + g[0].y * fy;
        const float vb = g[1].x * (fx - 1.f) + g[1].y * fy;
        const float vc = g[2].x * fx + g[2].y * (fy - 1.f);
        const float vd = g[3].x * (fx - 1.f) + g[3].y * (fy - 1.f);
        const float wx = fx * fx * fx * (fx * (fx * 6.f - 15.f) + 10.f);
        const float wy = fy * fy * fy * (fy * (fy * 6.f - 15.f) + 10.f);
        const float k = va - vb - vc + vd;
        return 2.f * (va + wx * (vb - va) + wy * (vc - va) + wx * wy * k);
    }
    void cellGradients(float ix, float iy, const std::array<float, 2>& base, const std::array<float, 2>& rot,
                       Gradient (&g)[4])
    {
        const float cx = ix * rot[1] - iy * rot[0];
        const float cy = ix * rot[0] + iy * rot[1];
        g[0] = gradient(cx, cy, base);
        g[1] = gradient(cx + rot[1], cy + rot[0], base);
        g[2] = gradient(cx - rot[0], cy + rot[1], base);
        g[3] = gradient(cx + rot[1] - rot[0], cy + rot[0] + rot[1], base);
    }
} // namespace

float evaluate(const std::array<float, 2>& b, const std::array<float, 2>& base, const std::array<float, 2>& rot)
{
    const float n = rot[0] * rot[0] + rot[1] * rot[1];
    const float ux = (rot[1] * b[0] + rot[0] * b[1]) / n;
    const float uy = (rot[1] * b[1] - rot[0] * b[0]) / n;
    const float ix = std::floor(ux), iy = std::floor(uy);
    Gradient g[4];
    cellGradients(ix, iy, base, rot, g);
    return cellValue(g, ux - ix, uy - iy);
}

std::vector<std::uint8_t> bake(const std::array<float, 2>& base, const std::array<float, 2>& rot, unsigned width,
                               unsigned height)
{
    std::vector<std::uint8_t> out(static_cast<size_t>(width) * height);
    const float n = rot[0] * rot[0] + rot[1] * rot[1];
    Gradient g[4];
    bool hasCell = false;
    float lastX = 0.f, lastY = 0.f;
    for(unsigned j = 0; j < height; j++)
    {
        const float by = (static_cast<float>(j) + 0.5f) / static_cast<float>(height) * base[1];
        for(unsigned i = 0; i < width; i++)
        {
            const float bx = (static_cast<float>(i) + 0.5f) / static_cast<float>(width) * base[0];
            const float ux = (rot[1] * bx + rot[0] * by) / n;
            const float uy = (rot[1] * by - rot[0] * bx) / n;
            const float ix = std::floor(ux), iy = std::floor(uy);
            if(!hasCell || ix != lastX || iy != lastY)
            {
                cellGradients(ix, iy, base, rot, g);
                hasCell = true;
                lastX = ix;
                lastY = iy;
            }
            const float v = cellValue(g, ux - ix, uy - iy);
            const float t = std::min(std::max(0.5f + 0.5f * v / BAKE_RANGE, 0.f), 1.f);
            out[static_cast<size_t>(j) * width + i] = static_cast<std::uint8_t>(std::lround(t * 255.f));
        }
    }
    return out;
}

} // namespace graphicsMod::worldNoise
