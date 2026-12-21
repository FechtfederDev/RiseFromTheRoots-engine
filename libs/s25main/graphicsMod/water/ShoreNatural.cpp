// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Parts of the shore distance for the natural coast (water_natural): the feet of the stones at the water and the
// shade of level ground under the water, the reach of large lakes behind their straits. No GL.

#include "RTTR_Assert.h"
#include "graphicsMod/WaterSurface.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/frame/FrameContext.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <queue>
#include <stdexcept>
#include <utility>
#include <vector>

namespace graphicsMod::waterSurface {

namespace {
    /// Share of the extent of the sprite of a stone to the sides that is its foot (the sprite overhangs a little)
    constexpr float STONE_FOOT_SHARE = 0.85f;
    /// Share of the height of the sprite above its node that its foot reaches back on the ground
    constexpr float STONE_FOOT_DEPTH = 0.8f;
    /// Ground pixels per node spacing down the map (a row times the ground plane)
    constexpr float ROW_GROUND_PX = ShoreDistance::SURF_ROW * frame::NODE_DX;
    /// The lee of a stone: as wide as its foot right behind it, wider by this share of its length at its end; how calm
    /// the water is right behind the foot
    constexpr float STONE_LEE_SPREAD = 0.5f;
    constexpr float STONE_LEE_CALM = 0.8f;
} // namespace

bool isStoneDecoration(unsigned file, unsigned id)
{
    constexpr unsigned MAP_OBJECTS = 0xFFFFu;
    return file == MAP_OBJECTS && (id == 502 || id == 504 || id == 511 || (id >= 551 && id <= 555));
}

StoneFoot getStoneFoot(unsigned node, float leftPx, float rightPx, float abovePx, float belowPx, float minPx)
{
    StoneFoot foot;
    foot.node = node;
    foot.left = std::max(STONE_FOOT_SHARE * leftPx, minPx);
    foot.right = std::max(STONE_FOOT_SHARE * rightPx, minPx);
    const float wide = std::max(foot.left, foot.right);
    foot.back = std::clamp(STONE_FOOT_DEPTH * abovePx * frame::GROUND_Y_SCALE, minPx, wide);
    foot.front = std::clamp(belowPx * frame::GROUND_Y_SCALE, minPx, wide);
    return foot;
}

void ShoreDistance::setStones(const std::vector<StoneFoot>& stones)
{
    const auto same = [](const StoneFoot& a, const StoneFoot& b) {
        return a.node == b.node && a.left == b.left && a.right == b.right && a.front == b.front && a.back == b.back;
    };
    if(stones.size() == stones_.size() && std::equal(stones.begin(), stones.end(), stones_.begin(), same))
        return;
    stones_ = stones;
    stoneSerial_ = nextSerial();
    const auto size = getStoneTextureSize();
    // (R: the signed distance, far from every foot 1; G: no lee; B: facing the sea; A unused)
    stoneTexture_.assign(static_cast<size_t>(size[0]) * size[1] * 4, 0);
    for(size_t i = 0; i < stoneTexture_.size(); i += 4)
    {
        stoneTexture_[i] = 255;
        stoneTexture_[i + 2] = 255;
        stoneTexture_[i + 3] = 255;
    }
    if(stones_.empty())
        return;
    const float mapW = static_cast<float>(width_) * frame::NODE_DX;
    const float mapH = static_cast<float>(height_) * ROW_GROUND_PX;
    std::vector<float> bestD(static_cast<size_t>(size[0]) * size[1], STONE_RANGE_PX);
    for(const StoneFoot& stone : stones_)
    {
        RTTR_Assert(stone.node < width_ * height_);
        const unsigned nx = stone.node % width_, ny = stone.node / width_;
        const float cx = (static_cast<float>(nx) + 0.5f * static_cast<float>(ny & 1u)) * frame::NODE_DX;
        const float cy = static_cast<float>(ny) * ROW_GROUND_PX;
        // Towards the open water: to the neighbours that are water all around, else away from the nearest shore
        std::array<float, 2> sea = {{0.f, 0.f}};
        for(unsigned dir = 0; dir < 6; dir++)
        {
            const unsigned nb = math::neighbourIndex(nx, ny, dir, width_, height_);
            if(nodeDistance_[nb] == 0)
                continue;
            const unsigned bx = nb % width_, by = nb / width_;
            float dx = (static_cast<float>(bx) + 0.5f * static_cast<float>(by & 1u)) * frame::NODE_DX - cx;
            float dy = static_cast<float>(by) * ROW_GROUND_PX - cy;
            dx -= mapW * std::round(dx / mapW);
            dy -= mapH * std::round(dy / mapH);
            sea[0] += dx;
            sea[1] += dy;
        }
        if(std::hypot(sea[0], sea[1]) < 1e-3f)
            sea = {{-flow_[stone.node * 2], -flow_[stone.node * 2 + 1]}};
        const float seaLen = std::hypot(sea[0], sea[1]);
        const bool hasSea = seaLen > 1e-3f;
        if(hasSea)
            sea = {{sea[0] / seaLen, sea[1] / seaLen}};
        const float reach = std::max(stone.left, stone.right) + STONE_LEE_PX + STONE_RANGE_PX;
        const int x0 = static_cast<int>(std::floor((cx - reach) / frame::NODE_DX * STONE_TEXELS));
        const int x1 = static_cast<int>(std::ceil((cx + reach) / frame::NODE_DX * STONE_TEXELS));
        const int y0 = static_cast<int>(std::floor((cy - reach) / ROW_GROUND_PX * STONE_TEXELS));
        const int y1 = static_cast<int>(std::ceil((cy + reach) / ROW_GROUND_PX * STONE_TEXELS));
        for(int ty = y0; ty <= y1; ty++)
        {
            const float gy = (static_cast<float>(ty) + 0.5f) / STONE_TEXELS * ROW_GROUND_PX - cy;
            const unsigned row = math::wrapIndex(ty, size[1]);
            for(int tx = x0; tx <= x1; tx++)
            {
                const float gx = (static_cast<float>(tx) + 0.5f) / STONE_TEXELS * frame::NODE_DX - cx;
                const size_t texel = static_cast<size_t>(row) * size[0] + math::wrapIndex(tx, size[0]);
                // Signed distance to the ellipse of the foot (scaled by its semi-axes on each side)
                const float ax = gx < 0.f ? stone.left : stone.right;
                const float ay = gy < 0.f ? stone.back : stone.front;
                const float k = std::hypot(gx / ax, gy / ay);
                const float d = k > 1e-4f ? (k - 1.f) * std::hypot(gx, gy) / k : -std::min(ax, ay);
                uint8_t* t = &stoneTexture_[texel * 4];
                if(d < bestD[texel])
                {
                    bestD[texel] = d;
                    t[0] =
                      static_cast<uint8_t>(std::lround(std::clamp(0.5f + 0.5f * d / STONE_RANGE_PX, 0.f, 1.f) * 255.f));
                    const float facing = hasSea ? (gx * sea[0] + gy * sea[1]) / std::max(std::hypot(gx, gy), 1.f) : 1.f;
                    t[2] = static_cast<uint8_t>(std::lround(math::smoothstep(-0.4f, 0.5f, facing) * 255.f));
                }
                if(!hasSea || d <= 0.f)
                    continue;
                // The lee: behind the stone seen from the open water, as wide as the foot, a little wider further back
                const float along = -(gx * sea[0] + gy * sea[1]);
                const float across = std::abs(gx * sea[1] - gy * sea[0]);
                const float half = 0.5f * (stone.left + stone.right);
                if(along <= 0.f || along >= STONE_LEE_PX)
                    continue;
                const float spread = half * (1.f + STONE_LEE_SPREAD * along / STONE_LEE_PX);
                const float lee = STONE_LEE_CALM * (1.f - along / STONE_LEE_PX)
                                  * (1.f - math::smoothstep(0.6f * spread, spread, across));
                t[1] = std::max(t[1], static_cast<uint8_t>(std::lround(std::clamp(lee, 0.f, 1.f) * 255.f)));
            }
        }
    }
}

unsigned ShoreDistance::getShadowOf(const std::vector<float>& heights, unsigned width, unsigned height, unsigned node)
{
    // World::recalcShadow: 64 + 9 a - 3 b - 6 c - 9 d with the altitudes (height / ALTITUDE_PX) of north east, two to
    // the west, west and south west of west, each minus that of the node
    const unsigned x = node % width, y = node / width;
    const auto west = [&](unsigned n) { return math::neighbourIndex(n % width, n / width, 0, width, height); };
    const unsigned northEast = math::neighbourIndex(x, y, 2, width, height), w = west(node), farWest = west(w),
                   southWestWest = west(math::neighbourIndex(x, y, 5, width, height));
    const float h = heights[node];
    const float s = 64.f
                    + (9.f * (heights[northEast] - h) - 3.f * (heights[farWest] - h) - 6.f * (heights[w] - h)
                       - 9.f * (heights[southWestWest] - h))
                        / ALTITUDE_PX;
    return static_cast<unsigned>(std::lround(std::clamp(s, 0.f, 128.f)));
}

float ShoreDistance::getRelativeShade(unsigned shadow)
{
    const auto shade = [](float s) { return -1.f / (256.f * 256.f) * s * s + 1.f / 90.f * s + 0.38f; };
    return shade(static_cast<float>(shadow)) / shade(64.f);
}

void ShoreDistance::setLevelShade(const std::vector<float>& heights)
{
    const unsigned width = width_, height = height_, numNodes = width * height;
    if(heights.size() != numNodes)
        throw std::invalid_argument("ShoreDistance: one height per node");
    // Corners of the triangles of node i as in build: 0 = (i, SW, SE), 1 = (i, SE, E)
    const auto corners = [&](unsigned node, unsigned tri) {
        const unsigned x = node % width, y = node / width;
        return std::array<unsigned, 3>{{node, math::neighbourIndex(x, y, tri == 0 ? 5 : 4, width, height),
                                        math::neighbourIndex(x, y, tri == 0 ? 4 : 3, width, height)}};
    };
    std::vector<float> shade(numNodes);
    for(unsigned node = 0; node < numNodes; node++)
        shade[node] = getRelativeShade(getShadowOf(heights, width, height, node));
    levelCorners_.assign(corners_.size() * LEVEL_FLOATS, 0.f);
    for(unsigned node = 0; node < numNodes; node++)
    {
        for(unsigned tri = 0; tri < 2; tri++)
        {
            const auto c = corners(node, tri);
            for(unsigned i = 0; i < 3; i++)
            {
                const unsigned idx = (node * 2 + tri) * 3 + i;
                levelCorners_[idx * LEVEL_FLOATS] = shade[c[i]];
                levelCorners_[idx * LEVEL_FLOATS + 1] = nodeDistance_[c[i]] > 0 ? 1.f : 0.f;
            }
        }
    }
    for(size_t idx = static_cast<size_t>(numNodes) * 2 * 3; idx < corners_.size(); idx++)
        levelCorners_[idx * LEVEL_FLOATS] = 1.f;
    serial_ = nextSerial();
}

void ShoreDistance::setLakeReach(const LakeReach& reach)
{
    if(reach == lakeReach_ && !lakeShareNodes_.empty())
        return;
    RTTR_Assert(reach.fromNodes >= 1.f && reach.fullNodes >= reach.fromNodes && reach.fadeNodes >= 0.f);
    lakeReach_ = reach;
    const unsigned width = width_, height = height_, numNodes = width * height;
    const float fromLog2 = std::log2(reach.fromNodes);
    // (a lake from a single size on: a step instead of a ramp)
    const float fullLog2 = std::max(std::log2(reach.fullNodes), fromLog2 + 0.01f);
    lakeShareNodes_.assign(numNodes, 0.f);
    std::priority_queue<std::pair<float, unsigned>> open;
    for(unsigned node = 0; node < numNodes; node++)
    {
        const float share = math::smoothstep(fromLog2, fullLog2, std::log2(std::max(bodyAreaNodes_[node], 1.f)));
        lakeShareNodes_[node] = share;
        if(share > 0.f && reach.fadeNodes > 0.f)
            open.emplace(share, node);
    }
    // (the largest first along the edges with water at them: each edge takes 1 / fadeNodes of it)
    const float perEdge = reach.fadeNodes > 0.f ? 1.f / reach.fadeNodes : 1.f;
    while(!open.empty())
    {
        const auto [value, node] = open.top();
        open.pop();
        if(value < lakeShareNodes_[node])
            continue;
        const float passed = value - perEdge;
        if(passed <= 0.f)
            continue;
        for(unsigned dir = 0; dir < 6; dir++)
        {
            if(!(waterEdges_[node] & (1u << dir)))
                continue;
            const unsigned nb = math::neighbourIndex(node % width, node / width, dir, width, height);
            if(passed > lakeShareNodes_[nb])
            {
                lakeShareNodes_[nb] = passed;
                open.emplace(passed, nb);
            }
        }
    }
    for(unsigned node = 0; node < numNodes; node++)
        bodyFetch_[node * 4u + 2u] = static_cast<uint8_t>(std::lround(lakeShareNodes_[node] * 255.f));
    bodyFetchSerial_ = nextSerial();
}

} // namespace graphicsMod::waterSurface
