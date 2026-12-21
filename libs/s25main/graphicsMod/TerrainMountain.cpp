// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "TerrainMountain.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/frame/FrameContext.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>

namespace graphicsMod::terrainMountain {

namespace {
    // BEGIN TERRAIN MOUNTAIN LIGHT (parsed by external benchmarks)
    // Elevation of the light (tangent, 30 degrees): from the direction of the sun, but lower than its height (low
    // enough that steep slopes away from it lie in the shadow of the ridge: a feeling of height)
    constexpr float LIGHT_ELEVATION_TAN = 0.5774f;
    // Ambient share of the slope light (the side facing away from the light keeps this much), strength of the cast
    // shadow, half width of its soft border (in the tangent of the angle to the light), how far it reaches
    constexpr float AMBIENT = 0.36f;
    // The slopes of the map are gentle in world units: the light sees them this much steeper (relief, not geometry)
    constexpr float RELIEF_SCALE = 2.2f;
    constexpr float CAST_STRENGTH = 0.4f;
    constexpr float CAST_SOFT = 0.14f;
    constexpr float CAST_STEP_PX = 16.f;
    constexpr unsigned CAST_STEPS = 28;
    // Occlusion in hollows and a little more light on ridges: per world pixel of height against the broad mean
    constexpr float OCCLUSION_PER_PX = 0.0018f;
    constexpr float OCCLUSION_MIN = 0.82f, OCCLUSION_MAX = 1.06f;
    // Exposure: height against the broad mean (this many world pixels from 0.5 to 1) and height in the map
    constexpr float EXPOSURE_RELIEF_PX = 70.f;
    constexpr float EXPOSURE_RELIEF_SHARE = 0.55f;
    // END TERRAIN MOUNTAIN LIGHT
    // Broad mean: Gaussian over this many nodes (sigma) up to the radius
    constexpr float BROAD_SIGMA = 2.2f;
    constexpr int BROAD_RADIUS = 4;
    // The factor on the shading of the original stays in this range
    constexpr float SHADE_MIN = 0.25f, SHADE_MAX = 4.f;
    // Nodes recomputed around a node whose height changed (the cast shadow reaches farthest)
    constexpr int REFRESH_RADIUS = static_cast<int>(CAST_STEP_PX * CAST_STEPS / frame::NODE_DX) + BROAD_RADIUS + 2;

    std::array<float, 3> normalized(const std::array<float, 3>& v)
    {
        const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        return {{v[0] / l, v[1] / l, v[2] / l}};
    }

    /// The 6 neighbours of a node (E, NE, NW, W, SW, SE) and their offsets on the ground
    std::array<unsigned, 6> neighbours(unsigned w, unsigned h, unsigned x, unsigned y)
    {
        const int ix = static_cast<int>(x), iy = static_cast<int>(y);
        const int s = (y & 1u) ? 1 : 0; // odd rows are shifted half a node to the right
        return {{math::wrapIndex(iy, h) * w + math::wrapIndex(ix + 1, w),
                 math::wrapIndex(iy - 1, h) * w + math::wrapIndex(ix + s, w),
                 math::wrapIndex(iy - 1, h) * w + math::wrapIndex(ix + s - 1, w),
                 math::wrapIndex(iy, h) * w + math::wrapIndex(ix - 1, w),
                 math::wrapIndex(iy + 1, h) * w + math::wrapIndex(ix + s - 1, w),
                 math::wrapIndex(iy + 1, h) * w + math::wrapIndex(ix + s, w)}};
    }
    constexpr std::array<std::array<float, 2>, 6> NEIGHBOUR_OFFSETS = {{{{frame::NODE_DX, 0.f}},
                                                                        {{frame::NODE_DX / 2, -NODE_DY}},
                                                                        {{-frame::NODE_DX / 2, -NODE_DY}},
                                                                        {{-frame::NODE_DX, 0.f}},
                                                                        {{-frame::NODE_DX / 2, NODE_DY}},
                                                                        {{frame::NODE_DX / 2, NODE_DY}}}};

    /// Offsets (in nodes, for even and odd rows) and weights of the broad mean
    struct BroadTap
    {
        int dx, dy;
        float weight;
    };
    const std::array<std::vector<BroadTap>, 2>& getBroadTaps()
    {
        static const std::array<std::vector<BroadTap>, 2> taps = [] {
            std::array<std::vector<BroadTap>, 2> res;
            for(unsigned parity = 0; parity < 2; parity++)
            {
                float sum = 0.f;
                for(int dy = -BROAD_RADIUS; dy <= BROAD_RADIUS; dy++)
                {
                    for(int dx = -BROAD_RADIUS - 1; dx <= BROAD_RADIUS + 1; dx++)
                    {
                        // ground offset: the row of the target is shifted if its parity differs
                        const int rowParity = (static_cast<int>(parity) + dy) & 1;
                        const float ox =
                          dx * frame::NODE_DX + (rowParity - static_cast<int>(parity)) * frame::NODE_DX / 2;
                        const float oy = dy * NODE_DY;
                        const float d = std::sqrt(ox * ox + oy * oy) / frame::NODE_DX;
                        if(d > BROAD_RADIUS + 0.01f)
                            continue;
                        const float wgt = std::exp(-d * d / (2.f * BROAD_SIGMA * BROAD_SIGMA));
                        res[parity].push_back({dx, dy, wgt});
                        sum += wgt;
                    }
                }
                for(auto& t : res[parity])
                    t.weight /= sum;
            }
            return res;
        }();
        return taps;
    }
} // namespace

const std::array<float, 3>& getLight()
{
    static const std::array<float, 3> light = [] {
        const std::array<float, 2> sun = frame::getSunOnGround();
        return normalized({{sun[0], sun[1], LIGHT_ELEVATION_TAN}});
    }();
    return light;
}

float getOriginalShade(float shadow)
{
    // TerrainRenderer::updateVertexColor
    const auto clr = [](float s) { return -1.f / (256.f * 256.f) * s * s + 1.f / 90.f * s + 0.38f; };
    return clr(shadow) / clr(64.f);
}

void Field::build(unsigned width, unsigned height, const std::vector<float>& altitude, const std::vector<float>& shadow)
{
    width_ = width;
    height_ = height;
    const size_t n = static_cast<size_t>(width) * height;
    if(altitude.size() != n || shadow.size() != n || n == 0)
    {
        *this = Field();
        return;
    }
    altitude_ = altitude;
    shadow_ = shadow;
    z_.resize(n);
    for(size_t i = 0; i < n; i++)
        z_[i] = altitude_[i] * HEIGHT_PER_UNIT;
    const auto mm = std::minmax_element(z_.begin(), z_.end());
    minZ_ = *mm.first;
    maxZ_ = *mm.second;
    z1_.assign(n, 0.f);
    broad_.assign(n, 0.f);
    slope_.assign(n, 1.f);
    cast_.assign(n, 0.f);
    fields_.assign(n, NodeField{});
    compute(0, 0, 0);
}

void Field::refresh(const std::vector<unsigned>& nodes, const std::vector<float>& altitude,
                    const std::vector<float>& shadow)
{
    if(fields_.empty() || altitude.size() != altitude_.size() || shadow.size() != shadow_.size())
        return;
    altitude_ = altitude;
    shadow_ = shadow;
    for(const unsigned node : nodes)
    {
        if(node < z_.size())
            z_[node] = altitude_[node] * HEIGHT_PER_UNIT;
    }
    // (the range of the heights of the map stays as built: the exposure of other nodes does not jump)
    for(const unsigned node : nodes)
    {
        if(node < z_.size())
            compute(static_cast<int>(node % width_), static_cast<int>(node / width_), REFRESH_RADIUS);
    }
}

float Field::getSlopeLight(unsigned node) const
{
    return slope_[node];
}

float Field::getCastShadow(unsigned node) const
{
    return cast_[node];
}

void Field::compute(int x0, int y0, int radius)
{
    const unsigned w = width_, h = height_;
    // Nodes of the window (all of them with radius 0)
    std::vector<unsigned> window;
    if(radius == 0 || 2 * radius + 1 >= static_cast<int>(std::min(w, h)))
    {
        window.resize(z_.size());
        for(unsigned i = 0; i < window.size(); i++)
            window[i] = i;
    } else
    {
        for(int dy = -radius; dy <= radius; dy++)
            for(int dx = -radius; dx <= radius; dx++)
                window.push_back(math::wrapIndex(y0 + dy, h) * w + math::wrapIndex(x0 + dx, w));
    }
    // Heights smoothed once (the slope from them: less of the noise of single nodes)
    for(const unsigned i : window)
    {
        const auto nb = neighbours(w, h, i % w, i / w);
        float sum = 0.f;
        for(const unsigned k : nb)
            sum += z_[k];
        z1_[i] = 0.5f * z_[i] + 0.5f * sum / 6.f;
    }
    // Broad mean (exposure, occlusion)
    const auto& taps = getBroadTaps();
    for(const unsigned i : window)
    {
        const int x = static_cast<int>(i % w), y = static_cast<int>(i / w);
        float sum = 0.f;
        for(const BroadTap& t : taps[y & 1])
            sum += t.weight * z1_[math::wrapIndex(y + t.dy, h) * w + math::wrapIndex(x + t.dx, w)];
        broad_[i] = sum;
    }
    // Height of the smoothed field at a ground position (bilinear between the rows and within each row)
    const auto heightAt = [&](float gx, float gy) {
        const float r = gy / NODE_DY;
        const float r0 = std::floor(r);
        const float fy = r - r0;
        float res = 0.f;
        for(int k = 0; k < 2; k++)
        {
            const int row = static_cast<int>(r0) + k;
            const float c = (gx - ((row & 1) ? frame::NODE_DX / 2 : 0.f)) / frame::NODE_DX;
            const float c0 = std::floor(c);
            const float fx = c - c0;
            const unsigned rr = math::wrapIndex(row, h);
            const float a = z1_[rr * w + math::wrapIndex(static_cast<int>(c0), w)];
            const float b = z1_[rr * w + math::wrapIndex(static_cast<int>(c0) + 1, w)];
            res += (k == 0 ? 1.f - fy : fy) * (a + (b - a) * fx);
        }
        return res;
    };
    const std::array<float, 3>& light = getLight();
    const float horiz = std::sqrt(light[0] * light[0] + light[1] * light[1]);
    const std::array<float, 2> toLight = {{light[0] / horiz, light[1] / horiz}};
    const float tanLight = light[2] / horiz;
    const float range = std::max(maxZ_ - minZ_, 1.f);
    for(const unsigned i : window)
    {
        const unsigned x = i % w, y = i / w;
        const auto nb = neighbours(w, h, x, y);
        // Slope: least squares over the 6 neighbours of the hexagonal lattice (sum of d d^T = 3 s^2 I)
        float gx = 0.f, gy = 0.f;
        for(unsigned k = 0; k < 6; k++)
        {
            gx += (z1_[nb[k]] - z1_[i]) * NEIGHBOUR_OFFSETS[k][0];
            gy += (z1_[nb[k]] - z1_[i]) * NEIGHBOUR_OFFSETS[k][1];
        }
        gx *= RELIEF_SCALE / (3.f * frame::NODE_DX * frame::NODE_DX);
        gy *= RELIEF_SCALE / (3.f * frame::NODE_DX * frame::NODE_DX);
        const auto normal = normalized({{-gx, -gy, 1.f}});
        const float diffuse = std::max(normal[0] * light[0] + normal[1] * light[1] + normal[2] * light[2], 0.f);
        slope_[i] = diffuse / light[2];
        // Cast shadow: the steepest rise of the ground towards the light against the angle of the light
        const float px = x * frame::NODE_DX + ((y & 1u) ? frame::NODE_DX / 2 : 0.f), py = y * NODE_DY;
        float steepest = -1e9f;
        for(unsigned s = 1; s <= CAST_STEPS; s++)
        {
            const float t = s * CAST_STEP_PX;
            steepest = std::max(steepest, (heightAt(px + toLight[0] * t, py + toLight[1] * t) - z1_[i]) / t);
        }
        cast_[i] = math::smoothstep(tanLight - CAST_SOFT, tanLight + CAST_SOFT, RELIEF_SCALE * steepest);
        const float relief = z1_[i] - broad_[i];
        const float occlusion = std::clamp(1.f + OCCLUSION_PER_PX * relief, OCCLUSION_MIN, OCCLUSION_MAX);
        const float shade = (AMBIENT + (1.f - AMBIENT) * slope_[i] * (1.f - CAST_STRENGTH * cast_[i])) * occlusion;
        NodeField& f = fields_[i];
        f.height = z_[i];
        const float rel = std::clamp(0.5f + 0.5f * relief / EXPOSURE_RELIEF_PX, 0.f, 1.f);
        const float abs = (z1_[i] - minZ_) / range;
        f.exposure = std::clamp(EXPOSURE_RELIEF_SHARE * rel + (1.f - EXPOSURE_RELIEF_SHARE) * abs, 0.f, 1.f);
        f.shade = std::clamp(shade / std::max(getOriginalShade(shadow_[i]), 1e-3f), SHADE_MIN, SHADE_MAX);
        f.steep = std::min(std::sqrt(gx * gx + gy * gy) / RELIEF_SCALE, 1.f);
    }
}

AttributeScope::AttributeScope(const float* data) : active_(data != nullptr)
{
    if(!active_)
        return;
    // (a client array: no buffer bound while the pointer is set, the pointer keeps that)
    GLint prevBuffer = 0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glClientActiveTexture(GL_TEXTURE0 + ATTRIBUTE_UNIT);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glTexCoordPointer(4, GL_FLOAT, 0, data);
    glClientActiveTexture(GL_TEXTURE0);
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(prevBuffer));
}

AttributeScope::~AttributeScope()
{
    if(!active_)
        return;
    glClientActiveTexture(GL_TEXTURE0 + ATTRIBUTE_UNIT);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glClientActiveTexture(GL_TEXTURE0);
}

std::vector<float> getEdgeZone(unsigned width, unsigned height, const std::vector<float>& rockShare)
{
    const size_t n = static_cast<size_t>(width) * height;
    std::vector<float> zone(n, 1.f);
    if(rockShare.size() != n || n == 0)
        return zone;
    // One blur over the neighbours (the zone reaches about two nodes into the rock and one into the other ground)
    for(unsigned y = 0; y < height; y++)
    {
        for(unsigned x = 0; x < width; x++)
        {
            const unsigned i = y * width + x;
            float sum = 0.f;
            for(const unsigned k : neighbours(width, height, x, y))
                sum += rockShare[k];
            const float q = 0.4f * rockShare[i] + 0.6f * sum / 6.f;
            zone[i] = std::clamp((1.f - q) / 0.45f, 0.f, 1.f);
        }
    }
    return zone;
}

void applyEdgeZone(NodeField& field, float zone)
{
    // (strength of the former edge level 2)
    constexpr float EDGE_STRENGTH = 0.8f;
    const float k = EDGE_STRENGTH * zone;
    field.exposure *= 1.f - 0.45f * k;
    field.steep *= 1.f - 0.9f * k;
}

const char* getGlsl()
{
    // (the field of the vertex shader: height in world pixels, exposure, factor on the shading of the original,
    // steepness; the snow look reads it)
    return "varying vec4 vMount;\n";
}

} // namespace graphicsMod::terrainMountain
