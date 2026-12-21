// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/core/RoundedPath.h"
#include <boost/test/unit_test.hpp>
#include <array>
#include <cmath>
#include <map>
#include <random>
#include <utility>
#include <vector>

BOOST_AUTO_TEST_SUITE(RoundedPathSuite)

BOOST_AUTO_TEST_CASE(RoundedPathCorners)
{
    using namespace graphicsMod::roundedPath;
    // Zigzag bend of 90 degrees as on waterways (south east, then south west), trim 6: arc through the corner
    const Vec2 a = {{100.f, 100.f}}, node = {{128.f, 128.f}}, b = {{100.f, 156.f}};
    const Corner c = makeCorner(node, a, b, 6.f);
    BOOST_TEST_REQUIRE(c.rounded);
    BOOST_TEST(std::abs(getDeviation(c) - 6.f * std::tan(3.14159265f / 8.f)) < 1e-3f); // trim * tan(turn / 4)
    // Inside the corner (towards the legs), independent of the order of the legs
    BOOST_TEST(c.mid[0] < node[0]);
    const Corner c2 = makeCorner(node, b, a, 6.f);
    BOOST_TEST(c2.mid[0] == c.mid[0]);
    BOOST_TEST(c2.mid[1] == c.mid[1]);
    // Straight on: nothing to round; short legs limit the trim
    BOOST_TEST(!makeCorner(node, a, {{156.f, 156.f}}, 6.f).rounded);
    const Corner shortLeg = makeCorner(node, {{124.f, 124.f}}, b, 6.f);
    BOOST_TEST_REQUIRE(shortLeg.rounded);
    BOOST_TEST(shortLeg.trim <= MAX_TRIM_SHARE * std::sqrt(32.f) + 1e-4f);
    // Sharp bend (east, then south west: 135 degrees) stays within a few pixels
    const Corner sharp = makeCorner({{156.f, 50.f}}, {{100.f, 50.f}}, {{128.f, 78.f}}, 6.f);
    BOOST_TEST(getDeviation(sharp) < 4.5f);

    // Polyline: samples on the arc lie on the circle, the position along keeps the spacing of the straight leg
    const std::vector<Sample> path = roundPolyline({a, node, b}, 6.f, 4);
    // per leg: free node, end of the stretch, arc from its tangent point to its middle (5 samples)
    BOOST_TEST_REQUIRE(path.size() == 14u);
    const float len = std::sqrt(2.f) * 28.f;
    BOOST_TEST(path.front().along == 0.f);
    BOOST_TEST(path.front().pos == a);
    BOOST_TEST(path[6].along == len);
    BOOST_TEST(path[7].along == 0.f);
    // Middle of the arc: the same point ends the first leg and starts the second
    BOOST_TEST(path[6].pos == path[7].pos);
    BOOST_TEST(path[6].pos == c.mid);
    for(unsigned i = 2; i <= 6; i++)
    {
        const float dx = path[i].pos[0] - c.center[0], dy = path[i].pos[1] - c.center[1];
        BOOST_TEST(std::abs(std::sqrt(dx * dx + dy * dy) - c.radius) < 1e-3f);
        BOOST_TEST(std::abs(path[i].normal[0] * path[i].normal[0] + path[i].normal[1] * path[i].normal[1] - 1.f)
                   < 1e-4f);
        if(i > 2)
        {
            // True arc length on the arc
            const float sx = path[i].pos[0] - path[i - 1].pos[0], sy = path[i].pos[1] - path[i - 1].pos[1];
            BOOST_TEST(std::abs(path[i].along - path[i - 1].along - std::sqrt(sx * sx + sy * sy)) < 0.05f);
        }
    }
    for(unsigned i = 1; i < 7; i++)
        BOOST_TEST(path[i].along >= path[i - 1].along);
    // The stretch before the arc makes up for the shorter way round: never slower than the straight leg
    const float gx = path[2].pos[0] - path[1].pos[0], gy = path[2].pos[1] - path[1].pos[1];
    BOOST_TEST(path[2].along - path[1].along >= std::sqrt(gx * gx + gy * gy));
    // Every sample stays close to the straight legs (the ships keep the angular route)
    for(const Sample& smp : path)
    {
        const float d1 = std::abs((smp.pos[0] - a[0]) - (smp.pos[1] - a[1])) / std::sqrt(2.f);
        const float d2 = std::abs((smp.pos[0] - node[0]) + (smp.pos[1] - node[1])) / std::sqrt(2.f);
        BOOST_TEST(std::min(d1, d2) <= getDeviation(c) + 1e-3f);
    }

    // Continuations: only where exactly two legs meet
    const std::vector<std::array<Vec2, 2>> legs = {
      {{a, node}}, {{b, node}}, {{b, {{80.f, 170.f}}}}, {{b, {{130.f, 180.f}}}}};
    const auto next = findContinuations(legs);
    BOOST_TEST(next[0][1] == 1);
    BOOST_TEST(next[1][1] == 0);
    BOOST_TEST(next[0][0] == -1);
    BOOST_TEST(next[1][0] == -1); // three legs meet at b (a flag)
    BOOST_TEST(next[2][1] == -1);
}

BOOST_AUTO_TEST_CASE(RoundedPathContinuationsAsMap)
{
    using namespace graphicsMod::roundedPath;
    // The former way (ends grouped in a std::map by position) as the reference: the same result for many networks
    // with shared nodes, legs given twice, legs from a node to itself and -0 next to 0
    const auto reference = [](const std::vector<std::array<Vec2, 2>>& legs) {
        std::map<std::pair<float, float>, std::vector<std::pair<int, int>>> ends;
        for(unsigned i = 0; i < legs.size(); i++)
        {
            for(int e = 0; e < 2; e++)
                ends[{legs[i][e][0], legs[i][e][1]}].emplace_back(static_cast<int>(i), e);
        }
        std::vector<std::array<int, 2>> res(legs.size(), {{-1, -1}});
        for(const auto& entry : ends)
        {
            const auto& at = entry.second;
            if(at.size() != 2 || at[0].first == at[1].first)
                continue;
            res[at[0].first][at[0].second] = at[1].first;
            res[at[1].first][at[1].second] = at[0].first;
        }
        return res;
    };
    std::mt19937 rng(42);
    std::uniform_int_distribution<int> coord(-3, 3);
    std::uniform_int_distribution<int> count(0, 40);
    for(unsigned round = 0; round < 500; round++)
    {
        std::vector<std::array<Vec2, 2>> legs(count(rng));
        for(auto& leg : legs)
        {
            for(Vec2& end : leg)
            {
                const int x = coord(rng), y = coord(rng);
                end = {{x == 0 && (rng() & 1u) ? -0.f : x * 16.f, y * 10.5f}};
            }
        }
        BOOST_TEST_REQUIRE((findContinuations(legs) == reference(legs)));
    }
}

BOOST_AUTO_TEST_SUITE_END()
