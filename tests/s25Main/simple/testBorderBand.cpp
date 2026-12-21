// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/borderband/BorderBand.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace borderBand = graphicsMod::borderBand;
using borderBand::Stone;

namespace {
/// Colours of two players
constexpr unsigned BLUE = 0xFF0079DB;
constexpr unsigned RED = 0xFFD70000;
/// Half the width of a node and the height of a row of the map in world pixels: the neighbours of a node
constexpr float HALF_NODE = 28.f;
constexpr float ROW = 28.f;
/// Radius of the light of the band in world pixels
constexpr float RADIUS = 15.f;
/// Largest turn of the band where two of its pieces meet after rounding, in radians: a little above 15 degrees, the
/// pieces of a curve turn by that much along it
constexpr float MAX_JOIN_TURN = 0.3f;
/// A curve drawn in straight pieces lies up to this many pixels further from its node than the curve itself
constexpr float PIECE_SAG = 0.5f;
/// Two ends of pieces closer than this in pixels meet
constexpr float SAME_POINT = 0.01f;

using Node = std::array<float, 2>;

/// The stones of a border of color through nodes, as the world view draws them: one on each node, one between each
/// two of them with its line from the one to the other
std::vector<Stone> getBorder(const std::vector<Node>& nodes, const unsigned color = BLUE)
{
    std::vector<Stone> stones;
    for(size_t i = 0; i < nodes.size(); i++)
    {
        stones.push_back(Stone{nodes[i][0], nodes[i][1], 0.f, 0.f, color});
        if(i + 1 < nodes.size())
        {
            const float halfX = (nodes[i + 1][0] - nodes[i][0]) / 2.f, halfY = (nodes[i + 1][1] - nodes[i][1]) / 2.f;
            stones.push_back(Stone{nodes[i][0] + halfX, nodes[i][1] + halfY, halfX, halfY, color});
        }
    }
    return stones;
}

bool isLine(const Stone& stone)
{
    return stone.dx != 0.f || stone.dy != 0.f;
}

bool isSame(const std::vector<Stone>& a, const std::vector<Stone>& b)
{
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](const Stone& l, const Stone& r) {
               return l.x == r.x && l.y == r.y && l.dx == r.dx && l.dy == r.dy && l.color == r.color;
           });
}

/// Distance of (x, y) to the middle line of the band of the pieces
float getDistanceToBand(const std::vector<Stone>& pieces, const float x, const float y)
{
    float nearest = std::numeric_limits<float>::max();
    for(const Stone& piece : pieces)
    {
        const float lengthSq = (piece.dx * piece.dx) + (piece.dy * piece.dy);
        float t = 0.f;
        if(lengthSq > 0.f)
            t = std::clamp((((x - piece.x) * piece.dx) + ((y - piece.y) * piece.dy)) / lengthSq, -1.f, 1.f);
        nearest = std::min(nearest, std::hypot(x - (piece.x + (t * piece.dx)), y - (piece.y + (t * piece.dy))));
    }
    return nearest;
}

/// Largest turn of the band where the lines of two pieces meet end to end, in radians
float getLargestTurn(const std::vector<Stone>& pieces)
{
    float largest = 0.f;
    for(const Stone& a : pieces)
    {
        for(const Stone& b : pieces)
        {
            if(&a == &b || !isLine(a) || !isLine(b))
                continue;
            // a runs into the join at its end sideA, b out of it from its end sideB
            for(const float sideA : {-1.f, 1.f})
            {
                for(const float sideB : {-1.f, 1.f})
                {
                    const float joinX = a.x + (sideA * a.dx), joinY = a.y + (sideA * a.dy);
                    if(std::hypot(joinX - (b.x + (sideB * b.dx)), joinY - (b.y + (sideB * b.dy))) > SAME_POINT)
                        continue;
                    const float inX = sideA * a.dx, inY = sideA * a.dy, outX = -sideB * b.dx, outY = -sideB * b.dy;
                    const float cosTurn =
                      ((inX * outX) + (inY * outY)) / (std::hypot(inX, inY) * std::hypot(outX, outY));
                    largest = std::max(largest, std::acos(std::clamp(cosTurn, -1.f, 1.f)));
                }
            }
        }
    }
    return largest;
}
} // namespace

BOOST_AUTO_TEST_SUITE(BorderBandSuite)

BOOST_AUTO_TEST_CASE(StraightBordersEndsAndForksStayAsTheyAre)
{
    const std::vector<Stone> straight = getBorder({{0.f, 0.f}, {2.f * HALF_NODE, 0.f}, {4.f * HALF_NODE, 0.f}});
    BOOST_TEST(isSame(borderBand::roundCorners(straight, RADIUS), straight));
    // A fork: three lines meet at the middle node
    std::vector<Stone> fork = getBorder({{0.f, 0.f}, {2.f * HALF_NODE, 0.f}, {3.f * HALF_NODE, ROW}});
    const std::vector<Stone> third = getBorder({{2.f * HALF_NODE, 0.f}, {3.f * HALF_NODE, -ROW}});
    fork.insert(fork.end(), third.begin() + 1, third.end());
    BOOST_TEST(isSame(borderBand::roundCorners(fork, RADIUS), fork));
    // The borders of two players meeting at a pixel make no corner
    std::vector<Stone> two = getBorder({{0.f, 0.f}, {HALF_NODE, ROW}});
    const std::vector<Stone> red = getBorder({{HALF_NODE, ROW}, {0.f, 2.f * ROW}}, RED);
    two.insert(two.end(), red.begin(), red.end());
    BOOST_TEST(isSame(borderBand::roundCorners(two, RADIUS), two));
}

BOOST_AUTO_TEST_CASE(CornersAreRoundAndStayOnTheBorder)
{
    // A zigzag down the map (corners of 90 degrees as drawn), a wide corner of 135 degrees and a sharp one of 45
    const std::vector<std::vector<Node>> borders = {
      {{0.f, 0.f}, {HALF_NODE, ROW}, {0.f, 2.f * ROW}, {HALF_NODE, 3.f * ROW}, {0.f, 4.f * ROW}},
      {{-HALF_NODE, ROW}, {0.f, 0.f}, {2.f * HALF_NODE, 0.f}},
      {{2.f * HALF_NODE, 0.f}, {0.f, 0.f}, {HALF_NODE, ROW}}};
    for(const std::vector<Node>& nodes : borders)
    {
        const std::vector<Stone> stones = getBorder(nodes);
        BOOST_TEST(getLargestTurn(stones) > 2.f * MAX_JOIN_TURN);
        const std::vector<Stone> band = borderBand::roundCorners(stones, RADIUS);
        BOOST_TEST(getLargestTurn(band) <= MAX_JOIN_TURN);
        for(const Stone& piece : band)
            BOOST_TEST(piece.color == BLUE);
        // The band passes every stone between two nodes and every node within half its radius
        for(const Stone& stone : stones)
        {
            const float distance = getDistanceToBand(band, stone.x, stone.y);
            if(isLine(stone))
                BOOST_TEST(distance < SAME_POINT);
            else
                BOOST_TEST(distance <= (RADIUS / 2.f) + PIECE_SAG);
        }
        // The ends of the border stay where they were
        BOOST_TEST(getDistanceToBand(band, nodes.front()[0], nodes.front()[1]) == 0.f);
        BOOST_TEST(getDistanceToBand(band, nodes.back()[0], nodes.back()[1]) == 0.f);
    }
}

BOOST_AUTO_TEST_CASE(EndsOfLinesMatchTheirNodesToAPixel)
{
    // The world view rounds the feet of the stones and their ways to whole pixels: the corner is found all the same
    std::vector<Stone> stones = getBorder({{0.f, 0.f}, {HALF_NODE, ROW}, {0.f, 2.f * ROW}});
    for(Stone& stone : stones)
    {
        if(isLine(stone))
            stone.dx += 1.f;
    }
    BOOST_TEST(getLargestTurn(borderBand::roundCorners(stones, RADIUS)) <= MAX_JOIN_TURN);
}

BOOST_AUTO_TEST_SUITE_END()
