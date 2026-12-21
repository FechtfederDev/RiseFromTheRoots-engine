// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "RoundedPath.h"
#include "MathHelpers.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

namespace graphicsMod::roundedPath {

namespace {
    constexpr float HALF_PI = 1.5707963f;
    /// Share of a leg used to make up for the shorter way round a corner (with MAX_TRIM_SHARE at most half the leg)
    constexpr float MAX_STRETCH_SHARE = 0.15f;

    Vec2 sub(const Vec2& a, const Vec2& b) { return {{a[0] - b[0], a[1] - b[1]}}; }
    Vec2 add(const Vec2& a, const Vec2& b) { return {{a[0] + b[0], a[1] + b[1]}}; }
    Vec2 scale(const Vec2& a, float f) { return {{a[0] * f, a[1] * f}}; }

    /// Point at share s (0..1) of the arc from direction e1 to e2 (unit vectors from the center, angle theta)
    Vec2 onArc(const Corner& c, const Vec2& e1, const Vec2& e2, float theta, float s)
    {
        const float sinTheta = std::sin(theta);
        const float w1 = std::sin((1.f - s) * theta) / sinTheta;
        const float w2 = std::sin(s * theta) / sinTheta;
        return add(c.center, scale(add(scale(e1, w1), scale(e2, w2)), c.radius));
    }

    /// Samples of the half arc of corner c from its start on the leg (tangent point) to its middle, s from 0 to 1.
    /// legNormal: left normal of the leg, gives the side of the normals.
    std::vector<Sample> halfArc(const Corner& c, const Vec2& tangentPoint, const Vec2& legNormal, unsigned steps)
    {
        const Vec2 eT = scale(sub(tangentPoint, c.center), 1.f / c.radius);
        const Vec2 eM = {{-c.bisector[0], -c.bisector[1]}};
        const float side = math::dot(eT, legNormal) >= 0.f ? 1.f : -1.f;
        const float theta = std::acos(std::clamp(math::dot(eT, eM), -1.f, 1.f));
        std::vector<Sample> res;
        steps = std::max(steps, 1u);
        for(unsigned k = 0; k <= steps; k++)
        {
            const float s = static_cast<float>(k) / steps;
            Sample smp;
            if(k == 0)
            {
                smp.pos = tangentPoint;
                smp.normal = scale(eT, side);
            } else if(k == steps)
            {
                // Exactly the same point and normal for both legs meeting here
                smp.pos = c.mid;
                smp.normal = scale(eM, side);
            } else
            {
                smp.pos = onArc(c, eT, eM, theta, s);
                const Vec2 e = scale(sub(smp.pos, c.center), 1.f / c.radius);
                smp.normal = scale(e, side);
            }
            smp.along = s * c.arcHalf; // distance from the tangent point, turned into the position along by the caller
            res.push_back(smp);
        }
        return res;
    }
} // namespace

Corner makeCorner(const Vec2& node, const Vec2& a, const Vec2& b, float trim)
{
    Corner c;
    c.node = node;
    // Same result for (a, b) and (b, a)
    const bool swap = a[0] > b[0] || (a[0] == b[0] && a[1] > b[1]);
    const Vec2& p = swap ? b : a;
    const Vec2& q = swap ? a : b;
    const Vec2 dp = sub(p, node), dq = sub(q, node);
    const float lp = math::length(dp), lq = math::length(dq);
    if(!(lp > 0.f) || !(lq > 0.f))
        return c;
    const Vec2 up = scale(dp, 1.f / lp), uq = scale(dq, 1.f / lq);
    const float cosAngle = math::dot(up, uq); // cosine of the angle inside the corner
    // Straight on (turn below about 1 degree) or back the same way: no corner to round
    if(cosAngle < -0.9998f || cosAngle > 0.9999f)
        return c;
    const float t = std::min(trim, MAX_TRIM_SHARE * std::min(lp, lq));
    if(!(t > 0.f))
        return c;
    const float alpha = 0.5f * std::acos(cosAngle); // half the angle inside the corner
    const Vec2 bis = add(up, uq);
    c.bisector = scale(bis, 1.f / math::length(bis));
    c.trim = t;
    c.radius = t * std::tan(alpha);
    const float centerDist = t / std::cos(alpha);
    c.center = add(node, scale(c.bisector, centerDist));
    c.mid = add(node, scale(c.bisector, centerDist - c.radius));
    c.arcHalf = c.radius * (HALF_PI - alpha);
    c.rounded = true;
    return c;
}

float getDeviation(const Corner& corner)
{
    return corner.rounded ? math::length(sub(corner.mid, corner.node)) : 0.f;
}

Corner makeCornerWithin(const Vec2& node, const Vec2& a, const Vec2& b, const float maxDeviation)
{
    if(!(maxDeviation > 0.f))
        return Corner{};
    // The deviation grows linearly with the trim: the largest arc scaled down to the limit
    Corner corner = makeCorner(node, a, b, std::numeric_limits<float>::max());
    const float deviation = getDeviation(corner);
    if(deviation > maxDeviation)
        corner = makeCorner(node, a, b, corner.trim * maxDeviation / deviation);
    return corner;
}

std::vector<Sample> sampleLeg(const Vec2& from, const Vec2& to, const Corner* atFrom, const Corner* atTo,
                              unsigned arcSteps)
{
    std::vector<Sample> res;
    const Vec2 d = sub(to, from);
    const float len = math::length(d);
    if(!(len > 0.f))
        return res;
    const Vec2 u = scale(d, 1.f / len);
    const Vec2 n = {{-u[1], u[0]}};
    const auto usable = [](const Corner* c) { return c && c->rounded; };

    // Start: from the middle of the arc back to its tangent point, then the stretch making up for the arc
    if(usable(atFrom))
    {
        const Corner& c = *atFrom;
        std::vector<Sample> arc = halfArc(c, add(from, scale(u, c.trim)), n, arcSteps);
        for(auto it = arc.rbegin(); it != arc.rend(); ++it)
        {
            it->along = c.arcHalf - it->along;
            res.push_back(*it);
        }
        const float stretch = std::min(c.trim, MAX_STRETCH_SHARE * len);
        res.push_back({add(from, scale(u, c.trim + stretch)), n, c.trim + stretch});
    } else
        res.push_back({from, n, 0.f});

    // End: the stretch, the tangent point and the arc to its middle
    if(usable(atTo))
    {
        const Corner& c = *atTo;
        const float stretch = std::min(c.trim, MAX_STRETCH_SHARE * len);
        res.push_back({sub(to, scale(u, c.trim + stretch)), n, len - c.trim - stretch});
        for(Sample& s : halfArc(c, sub(to, scale(u, c.trim)), n, arcSteps))
        {
            s.along = len - c.arcHalf + s.along;
            res.push_back(s);
        }
        res.back().along = len; // exactly at the node's place along the leg
    } else
        res.push_back({to, n, len});
    return res;
}

std::vector<std::array<int, 2>> findContinuations(const std::vector<std::array<Vec2, 2>>& legs)
{
    // The ends of all legs grouped by position in a hash table (open addressing), kept from call to call: no
    // allocation per node, called every frame for all roads in view. Per position the number of ends and the first two
    // in the order of the legs; the result does not depend on the order of the positions.
    struct Slot
    {
        uint32_t x = 0, y = 0;              ///< bits of the position (-0 as 0, so equal floats are equal bits)
        unsigned count = 0;                 ///< 0: free
        std::array<int, 2> ends = {{0, 0}}; ///< leg * 2 + end
    };
    static thread_local std::vector<Slot> table;
    size_t size = 16;
    while(size < legs.size() * 4) // (at most half full)
        size *= 2;
    table.assign(size, Slot{});
    const auto bits = [](const float v) {
        const float pos = v == 0.f ? 0.f : v;
        uint32_t res;
        std::memcpy(&res, &pos, sizeof(res));
        return res;
    };
    for(unsigned i = 0; i < legs.size(); i++)
    {
        for(int e = 0; e < 2; e++)
        {
            const uint32_t x = bits(legs[i][e][0]), y = bits(legs[i][e][1]);
            uint32_t hash = (x * 0x9E3779B1u) ^ (y * 0x85EBCA77u);
            hash ^= hash >> 15;
            size_t idx = hash & (size - 1);
            while(table[idx].count != 0 && (table[idx].x != x || table[idx].y != y))
                idx = (idx + 1) & (size - 1);
            Slot& slot = table[idx];
            if(slot.count < 2)
                slot.ends[slot.count] = static_cast<int>(i * 2) + e;
            slot.x = x;
            slot.y = y;
            slot.count++;
        }
    }
    std::vector<std::array<int, 2>> res(legs.size(), {{-1, -1}});
    for(const Slot& slot : table)
    {
        // Exactly two ends there, of two different legs
        const int a = slot.ends[0], b = slot.ends[1];
        if(slot.count != 2 || a / 2 == b / 2)
            continue;
        res[a / 2][a % 2] = b / 2;
        res[b / 2][b % 2] = a / 2;
    }
    return res;
}

std::vector<Sample> roundPolyline(const std::vector<Vec2>& points, float trim, unsigned arcSteps)
{
    std::vector<Corner> corners(points.size());
    for(size_t i = 1; i + 1 < points.size(); i++)
        corners[i] = makeCorner(points[i], points[i - 1], points[i + 1], trim);
    std::vector<Sample> res;
    for(size_t i = 0; i + 1 < points.size(); i++)
    {
        const std::vector<Sample> leg = sampleLeg(points[i], points[i + 1], &corners[i], &corners[i + 1], arcSteps);
        res.insert(res.end(), leg.begin(), leg.end());
    }
    return res;
}

} // namespace graphicsMod::roundedPath
