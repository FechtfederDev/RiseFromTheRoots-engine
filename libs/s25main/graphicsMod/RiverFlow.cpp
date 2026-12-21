// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "RiverFlow.h"
#include "Register.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace graphicsMod::riverFlow {

namespace {
    struct State
    {
        bool view = false;
    };
    State& state()
    {
        static State s;
        return s;
    }

    /// Wrap-around index of a neighbour node as in RttR (0 W, 1 NW, 2 NE, 3 E, 4 SE, 5 SW; odd rows are shifted half a
    /// node to the right)
    unsigned neighbour(unsigned node, unsigned dir, unsigned w, unsigned h)
    {
        const int x = static_cast<int>(node % w), y = static_cast<int>(node / w);
        const int odd = y & 1;
        static constexpr std::array<int, 6> DY = {{0, -1, -1, 0, 1, 1}};
        const std::array<int, 6> dx = {{-1, odd - 1, odd, 1, odd, odd - 1}};
        const int iw = static_cast<int>(w), ih = static_cast<int>(h);
        const int nx = ((x + dx[dir]) % iw + iw) % iw, ny = ((y + DY[dir]) % ih + ih) % ih;
        return static_cast<unsigned>(ny * iw + nx);
    }

    /// The neighbours on the ground plane in node spacings (a regular hexagon of radius 1)
    constexpr std::array<std::array<float, 2>, 6> OFFSETS = {{{{-1.f, 0.f}},
                                                              {{-0.5f, -0.8660254f}},
                                                              {{0.5f, -0.8660254f}},
                                                              {{1.f, 0.f}},
                                                              {{0.5f, 0.8660254f}},
                                                              {{-0.5f, 0.8660254f}}}};

    float ramp(float v, float from, float to) { return std::clamp((v - from) / (to - from), 0.f, 1.f); }
} // namespace

static_assert(static_cast<int>(MAX_LEVEL) == reg::entry(reg::Key::water_river).maxValue);
void setLevel(unsigned level)
{
    reg::set(reg::Key::water_river, static_cast<int>(std::min(level, MAX_LEVEL)));
}

unsigned getLevel()
{
    return static_cast<unsigned>(reg::value(reg::Key::water_river));
}

void setView(bool on)
{
    state().view = on;
}

bool isViewOn()
{
    return state().view;
}

static_assert(static_cast<int>(MAX_LAKE) == reg::entry(reg::Key::water_river_lake).maxValue);
void setLake(unsigned mode)
{
    reg::set(reg::Key::water_river_lake, static_cast<int>(std::min(mode, MAX_LAKE)));
}

unsigned getLake()
{
    return static_cast<unsigned>(reg::value(reg::Key::water_river_lake));
}

bool isWanted()
{
    return static_cast<unsigned>(reg::value(reg::Key::water_river)) > 0 || state().view;
}

void Field::build(unsigned width, unsigned height, const std::vector<bool>& isWater, const std::vector<float>& altitude,
                  const std::vector<unsigned char>& steps, const std::vector<float>& shoreFlow)
{
    const unsigned n = width * height;
    if(isWater.size() != 2u * n || altitude.size() != n || steps.size() != n || shoreFlow.size() != 2u * n)
        throw std::invalid_argument("RiverFlow: need 2 triangles, a height, a distance and a flow per node");
    width_ = width;
    height_ = height;
    const auto nb = [&](unsigned node, unsigned dir) { return neighbour(node, dir, width, height); };
    // Water triangles around each node (node, west, north west, north east as in ShoreDistance)
    std::vector<unsigned char> wet(n, 0);
    for(unsigned i = 0; i < n; i++)
    {
        const unsigned w = nb(i, 0), nw = nb(i, 1), ne = nb(i, 2);
        unsigned count = 0;
        for(const unsigned tri : {i * 2, i * 2 + 1, w * 2 + 1, nw * 2, nw * 2 + 1, ne * 2})
            count += isWater[tri] ? 1u : 0u;
        wet[i] = static_cast<unsigned char>(count);
    }
    // Half width: the shore distance at the end of the steepest ascent from the node (the first neighbour with the
    // largest distance while it grows), the middle of the water the node belongs to. From the shore of the sea it leads
    // out to sea, from a river only to its middle.
    std::vector<unsigned> parent(n);
    for(unsigned i = 0; i < n; i++)
    {
        unsigned best = nb(i, 0);
        for(unsigned dir = 1; dir < 6; dir++)
        {
            const unsigned j = nb(i, dir);
            if(steps[j] > steps[best])
                best = j;
        }
        parent[i] = steps[best] > steps[i] ? best : i;
    }
    for(unsigned round = 0; round < 5; round++)
    {
        std::vector<unsigned> next(n);
        for(unsigned i = 0; i < n; i++)
            next[i] = parent[parent[i]];
        parent.swap(next);
    }
    // Open sea nearby: largest distance within SEA_ROUNDS nodes
    std::vector<unsigned char> reach(steps), nextReach(n);
    for(unsigned round = 0; round < SEA_ROUNDS; round++)
    {
        for(unsigned i = 0; i < n; i++)
        {
            unsigned char m = reach[i];
            for(unsigned dir = 0; dir < 6; dir++)
                m = std::max(m, reach[nb(i, dir)]);
            nextReach[i] = m;
        }
        reach.swap(nextReach);
    }
    narrow_.assign(n, 0.f);
    for(unsigned i = 0; i < n; i++)
    {
        if(!wet[i])
            continue;
        const float half = static_cast<float>(steps[parent[i]]);
        const float sea = ramp(static_cast<float>(reach[i]), SEA_FROM, SEA_TO);
        narrow_[i] = std::clamp((HALF_TO - half) / (HALF_TO - HALF_FROM), 0.f, 1.f) * (1.f - sea);
    }
    // Height of the water: the nodes in the water only (all six triangles water; the nodes at the bank carry the
    // height of the land there), smoothed over each other; nodes at the water without a height take the mean of their
    // neighbours with one
    std::vector<float> h(altitude), nextH(n);
    std::vector<bool> valid(n), nextValid(n);
    for(unsigned i = 0; i < n; i++)
        valid[i] = wet[i] == 6;
    for(unsigned round = 0; round < ALTITUDE_ROUNDS; round++)
    {
        for(unsigned i = 0; i < n; i++)
        {
            float sum = 0.f;
            unsigned count = 0;
            for(unsigned dir = 0; dir < 6; dir++)
            {
                const unsigned j = nb(i, dir);
                if(valid[j])
                {
                    sum += h[j];
                    count++;
                }
            }
            const float mean = count ? sum / static_cast<float>(count) : h[i];
            nextValid[i] = valid[i];
            if(valid[i])
                nextH[i] = 0.5f * h[i] + 0.5f * mean;
            else if(wet[i] && count)
            {
                nextH[i] = mean;
                nextValid[i] = true;
            } else
                nextH[i] = h[i];
        }
        h.swap(nextH);
        valid.swap(nextValid);
    }
    waterHeight_ = h;
    // Downhill: minus the gradient of the height, least squares over the neighbours with a height
    std::vector<float> axis(2 * n, 0.f);
    std::vector<float> nhat(2 * n, 0.f), along(n, 0.f);
    for(unsigned i = 0; i < n; i++)
    {
        // (direction to the nearest shore: its part is removed as far as it is clear, a = its length up to 1)
        const float fx = shoreFlow[i * 2], fy = shoreFlow[i * 2 + 1];
        const float fl = std::hypot(fx, fy);
        nhat[i * 2] = fx / std::max(fl, 1e-6f);
        nhat[i * 2 + 1] = fy / std::max(fl, 1e-6f);
        along[i] = std::min(fl, 1.f);
        if(!valid[i])
            continue;
        float m00 = 0.f, m01 = 0.f, m11 = 0.f, b0 = 0.f, b1 = 0.f;
        for(unsigned dir = 0; dir < 6; dir++)
        {
            const unsigned j = nb(i, dir);
            if(!valid[j])
                continue;
            const float ox = OFFSETS[dir][0], oy = OFFSETS[dir][1], d = h[j] - h[i];
            m00 += ox * ox;
            m01 += ox * oy;
            m11 += oy * oy;
            b0 += d * ox;
            b1 += d * oy;
        }
        const float det = m00 * m11 - m01 * m01;
        if(det <= 0.5f)
            continue;
        const float gx = (m11 * b0 - m01 * b1) / det, gy = (m00 * b1 - m01 * b0) / det;
        const float dx = -gx, dy = -gy;
        const float dn = dx * nhat[i * 2] + dy * nhat[i * 2 + 1];
        axis[i * 2] = dx - along[i] * dn * nhat[i * 2];
        axis[i * 2 + 1] = dy - along[i] * dn * nhat[i * 2 + 1];
    }
    // Smoothed along the water (and projected again)
    std::vector<float> nextAxis(2 * n);
    for(unsigned round = 0; round < DIRECTION_ROUNDS; round++)
    {
        for(unsigned i = 0; i < n; i++)
        {
            nextAxis[i * 2] = nextAxis[i * 2 + 1] = 0.f;
            if(!wet[i])
                continue;
            float sx = 0.f, sy = 0.f;
            unsigned count = 0;
            for(unsigned dir = 0; dir < 6; dir++)
            {
                const unsigned j = nb(i, dir);
                if(!wet[j])
                    continue;
                sx += axis[j * 2];
                sy += axis[j * 2 + 1];
                count++;
            }
            const float c = static_cast<float>(std::max(count, 1u));
            const float ax = 0.5f * axis[i * 2] + 0.5f * sx / c, ay = 0.5f * axis[i * 2 + 1] + 0.5f * sy / c;
            const float dn = ax * nhat[i * 2] + ay * nhat[i * 2 + 1];
            nextAxis[i * 2] = ax - along[i] * dn * nhat[i * 2];
            nextAxis[i * 2 + 1] = ay - along[i] * dn * nhat[i * 2 + 1];
        }
        axis.swap(nextAxis);
    }
    strength_.assign(n, 0.f);
    std::vector<float> slope(n, 0.f);
    for(unsigned i = 0; i < n; i++)
    {
        slope[i] = std::hypot(axis[i * 2], axis[i * 2 + 1]);
        strength_[i] = narrow_[i] * ramp(slope[i], SLOPE_FROM, SLOPE_TO);
    }
    // Connected pieces with too little drop stay calm, as those next to open water; pieces no longer along their flow
    // than LAKE_SHAPE times their width across are tilted lakes
    std::vector<bool> seen(n, false);
    std::vector<unsigned> stack, piece;
    std::vector<unsigned> mark(n, 0), ring, nextRing;
    unsigned stamp = 0;
    lake_.assign(n, 0);
    const auto isOpen = [&](unsigned i) { return wet[i] && static_cast<float>(steps[parent[i]]) >= HALF_TO; };
    for(unsigned start = 0; start < n; start++)
    {
        if(seen[start] || strength_[start] <= 0.f)
            continue;
        stack.assign(1, start);
        piece.clear();
        seen[start] = true;
        float lo = h[start], hi = h[start];
        while(!stack.empty())
        {
            const unsigned i = stack.back();
            stack.pop_back();
            piece.push_back(i);
            lo = std::min(lo, h[i]);
            hi = std::max(hi, h[i]);
            for(unsigned dir = 0; dir < 6; dir++)
            {
                const unsigned j = nb(i, dir);
                if(!seen[j] && strength_[j] > 0.f)
                {
                    seen[j] = true;
                    stack.push_back(j);
                }
            }
        }
        bool calm = hi - lo < MIN_DROP;
        // (open water within OPEN_GAP nodes through the water: rings around the piece)
        if(!calm)
        {
            stamp++;
            for(const unsigned i : piece)
                mark[i] = stamp;
            ring = piece;
            for(unsigned round = 0; round < OPEN_GAP && !calm && !ring.empty(); round++)
            {
                nextRing.clear();
                for(const unsigned i : ring)
                {
                    for(unsigned dir = 0; dir < 6; dir++)
                    {
                        const unsigned j = nb(i, dir);
                        if(mark[j] == stamp || !wet[j])
                            continue;
                        mark[j] = stamp;
                        if(isOpen(j))
                            calm = true;
                        nextRing.push_back(j);
                    }
                }
                ring.swap(nextRing);
            }
        }
        if(calm)
        {
            for(const unsigned i : piece)
                strength_[i] = 0.f;
            continue;
        }
        // Shape: extent along the mean direction of the flow and across it (on the ground plane, relative to the first
        // node so the piece may wrap around the map)
        float dx = 0.f, dy = 0.f;
        for(const unsigned i : piece)
        {
            dx += axis[i * 2] / std::max(slope[i], 1e-6f);
            dy += axis[i * 2 + 1] / std::max(slope[i], 1e-6f);
        }
        const float dl = std::max(std::hypot(dx, dy), 1e-6f);
        dx /= dl;
        dy /= dl;
        const auto ground = [&](unsigned i) {
            const unsigned x = i % width, y = i / width;
            return std::array<float, 2>{
              {static_cast<float>(x) + 0.5f * static_cast<float>(y & 1u), static_cast<float>(y) * ROW}};
        };
        const std::array<float, 2> origin = ground(piece.front());
        const float fw = static_cast<float>(width), fh = static_cast<float>(height) * ROW;
        float alongLo = 0.f, alongHi = 0.f, acrossLo = 0.f, acrossHi = 0.f;
        for(const unsigned i : piece)
        {
            std::array<float, 2> g = ground(i);
            float gx = g[0] - origin[0], gy = g[1] - origin[1];
            gx -= fw * std::round(gx / fw);
            gy -= fh * std::round(gy / fh);
            const float along = gx * dx + gy * dy, across = gy * dx - gx * dy;
            alongLo = std::min(alongLo, along);
            alongHi = std::max(alongHi, along);
            acrossLo = std::min(acrossLo, across);
            acrossHi = std::max(acrossHi, across);
        }
        if(alongHi - alongLo + 1.f < LAKE_SHAPE * (acrossHi - acrossLo + 1.f))
        {
            for(const unsigned i : piece)
                lake_[i] = 1;
        }
    }
    direction_.assign(2 * n, 0.f);
    for(unsigned i = 0; i < n; i++)
    {
        if(strength_[i] <= 0.f)
            continue;
        direction_[i * 2] = axis[i * 2] / std::max(slope[i], 1e-6f);
        direction_[i * 2 + 1] = axis[i * 2 + 1] / std::max(slope[i], 1e-6f);
    }
    // Wildness: the slope beyond the full flow, where whitewater shows (only where the water flows)
    riverWild_.assign(n, 0.f);
    for(unsigned i = 0; i < n; i++)
    {
        if(strength_[i] > 0.f)
            riverWild_[i] = narrow_[i] * ramp(slope[i], WILD_FROM, WILD_TO);
    }
    riverStrength_ = strength_;
    applyLakes();
}

void Field::setLakes(unsigned mode)
{
    mode = std::min(mode, MAX_LAKE);
    if(mode == lakeMode_)
        return;
    lakeMode_ = mode;
    if(!riverStrength_.empty())
        applyLakes();
}

void Field::applyLakes()
{
    const float factor = lakeMode_ == 0 ? 1.f : (lakeMode_ == 1 ? LAKE_CALM : 0.f);
    numFlowing_ = 0;
    wild_.assign(riverWild_.size(), 0.f);
    for(size_t i = 0; i < riverStrength_.size(); i++)
    {
        strength_[i] = lake_[i] ? riverStrength_[i] * factor : riverStrength_[i];
        // (calm cascades and calm lakes: no whitewater)
        wild_[i] = lake_[i] && lakeMode_ != 0 ? 0.f : riverWild_[i];
        if(strength_[i] > 0.f)
            numFlowing_++;
    }
    buildTexture();
}

void Field::buildTexture()
{
    const unsigned width = width_, height = height_;
    textureSize_ = {{width * TEXELS, height * TEXELS}};
    texture_.assign(static_cast<size_t>(textureSize_[0]) * textureSize_[1] * 4, 0);
    const auto byte = [](float v) { return static_cast<uint8_t>(std::lround(std::clamp(v, 0.f, 1.f) * 255.f)); };
    for(unsigned j = 0; j < textureSize_[1]; j++)
    {
        for(unsigned i = 0; i < textureSize_[0]; i++)
        {
            const float px = (static_cast<float>(i) + 0.5f) / static_cast<float>(TEXELS);
            const float py = (static_cast<float>(j) + 0.5f) / static_cast<float>(TEXELS) * ROW;
            // Linear between the nodes of the two rows around the texel (odd rows are shifted by half a node)
            const float fy = py / ROW;
            const int y0 = static_cast<int>(std::floor(fy));
            const float ty = fy - static_cast<float>(y0);
            std::array<float, 4> v = {{0.f, 0.f, 0.f, 0.f}};
            for(int k = 0; k < 2; k++)
            {
                const int ih = static_cast<int>(height), iw = static_cast<int>(width);
                const unsigned ry = static_cast<unsigned>(((y0 + k) % ih + ih) % ih);
                const float fx = px - 0.5f * static_cast<float>(ry & 1u);
                const int x0 = static_cast<int>(std::floor(fx));
                const float tx = fx - static_cast<float>(x0);
                for(int m = 0; m < 2; m++)
                {
                    const unsigned node = ry * width + static_cast<unsigned>(((x0 + m) % iw + iw) % iw);
                    const float wgt = (k ? ty : 1.f - ty) * (m ? tx : 1.f - tx);
                    v[0] += wgt * direction_[node * 2] * strength_[node];
                    v[1] += wgt * direction_[node * 2 + 1] * strength_[node];
                    v[2] += wgt * strength_[node];
                    // (calm water: half its narrowness; flowing water: a half and half its wildness; both 0.5
                    // where a calm narrow stretch meets a flowing one without wildness)
                    v[3] += wgt * (strength_[node] > 0.f ? 0.5f + 0.5f * wild_[node] : 0.5f * narrow_[node]);
                }
            }
            uint8_t* t = &texture_[(static_cast<size_t>(j) * textureSize_[0] + i) * 4];
            t[0] = byte(0.5f + 0.5f * v[0]);
            t[1] = byte(0.5f + 0.5f * v[1]);
            t[2] = byte(v[2]);
            t[3] = byte(v[3]);
        }
    }
    static unsigned serial = 0;
    serial_ = ++serial;
}

} // namespace graphicsMod::riverFlow
