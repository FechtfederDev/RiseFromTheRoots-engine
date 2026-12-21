// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/Register.h"
#include "graphicsMod/SoftRoads.h"
#include "graphicsMod/roadglow/RoadGlow.h"
#include <boost/test/unit_test.hpp>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>
#include <vector>

namespace reg = graphicsMod::reg;
namespace roadGlow = graphicsMod::roadGlow;
namespace softRoads = graphicsMod::softRoads;
using roadGlow::Vec2;

namespace {
/// Half the width of a node and the height of a row of the map in world pixels: the neighbours of a node
constexpr float HALF_NODE = 28.f;
constexpr float ROW = 28.f;
/// Limit of the rounding in world pixels for most tests, below the largest arc of the bend of BEND
constexpr float MAX_DEVIATION = 2.f;
/// Two points closer than this in pixels are the same
constexpr float SAME_POINT = 0.01f;

using Piece = std::array<Vec2, 2>;

/// Every switch of the register on its default for each test
struct SwitchDefaults
{
    SwitchDefaults() { reg::resetToDefaults(); }
    ~SwitchDefaults() { reg::resetToDefaults(); }
};

float getDistance(const Vec2& a, const Vec2& b)
{
    return std::hypot(a[0] - b[0], a[1] - b[1]);
}

/// Distance of point from the straight line through a and b
float getDistanceFromLine(const Vec2& point, const Vec2& a, const Vec2& b)
{
    const float dx = b[0] - a[0], dy = b[1] - a[1];
    return std::abs((dx * (point[1] - a[1])) - (dy * (point[0] - a[0]))) / std::hypot(dx, dy);
}

/// A road bending at the node (0, 0): from the left neighbour to it, then on to the neighbour down right
const std::vector<Piece> BEND = {{{{{-2.f * HALF_NODE, 0.f}}, {{0.f, 0.f}}}}, {{{{0.f, 0.f}}, {{HALF_NODE, ROW}}}}};
/// The lines of roadGlow::roundBends one by one
std::vector<std::vector<Vec2>> roundBendsPerPiece(const std::vector<Piece>& pieces, float maxDeviation)
{
    const roadGlow::Lines lines = roadGlow::roundBends(pieces, maxDeviation);
    BOOST_TEST_REQUIRE(lines.ends.size() == pieces.size());
    BOOST_TEST_REQUIRE(lines.ends.back() == lines.points.size());
    std::vector<std::vector<Vec2>> res;
    size_t first = 0;
    for(const size_t end : lines.ends)
    {
        res.emplace_back(lines.points.begin() + static_cast<std::ptrdiff_t>(first),
                         lines.points.begin() + static_cast<std::ptrdiff_t>(end));
        first = end;
    }
    return res;
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(RoadGlowSuite, SwitchDefaults)

BOOST_AUTO_TEST_CASE(StagesOfTheRounding)
{
    BOOST_TEST(roadGlow::getMaxDeviation(0) == 0.f);
    // At stage 1 the light bends as far as the soft roads do at their setting
    for(unsigned round = 0; round <= softRoads::MAX_ROUND; round++)
    {
        softRoads::setRound(round);
        BOOST_TEST(roadGlow::getMaxDeviation(1) == softRoads::getMaxDeviation(round));
    }
    BOOST_TEST(roadGlow::getMaxDeviation(roadGlow::MAX_SMOOTH_STAGE) == std::numeric_limits<float>::infinity());
}

BOOST_AUTO_TEST_CASE(WithoutRoundingThePiecesStayStraight)
{
    const std::vector<std::vector<Vec2>> lines = roundBendsPerPiece(BEND, 0.f);
    BOOST_TEST_REQUIRE(lines.size() == BEND.size());
    for(size_t i = 0; i < BEND.size(); i++)
    {
        BOOST_TEST_REQUIRE(lines[i].size() == 2u);
        BOOST_TEST((lines[i][0] == BEND[i][0]));
        BOOST_TEST((lines[i][1] == BEND[i][1]));
    }
}

BOOST_AUTO_TEST_CASE(BendIsRoundedWithinTheLimit)
{
    const std::vector<std::vector<Vec2>> lines = roundBendsPerPiece(BEND, MAX_DEVIATION);
    BOOST_TEST_REQUIRE(lines.size() == BEND.size());
    BOOST_TEST_REQUIRE(lines[0].size() > 2u);
    BOOST_TEST_REQUIRE(lines[1].size() > 2u);
    // The far ends stay, both lines meet exactly in the middle of the arc, as far from the node as the limit allows
    BOOST_TEST((lines[0].front() == BEND[0][0]));
    BOOST_TEST((lines[1].back() == BEND[1][1]));
    BOOST_TEST((lines[0].back() == lines[1].front()));
    BOOST_TEST(getDistance(lines[0].back(), BEND[0][1]) == MAX_DEVIATION, boost::test_tools::tolerance(0.001f));
    // No point of a line leaves the straight piece by more than the limit
    for(size_t i = 0; i < BEND.size(); i++)
    {
        for(const Vec2& point : lines[i])
            BOOST_TEST(getDistanceFromLine(point, BEND[i][0], BEND[i][1]) <= MAX_DEVIATION + SAME_POINT);
    }
}

BOOST_AUTO_TEST_CASE(WithoutLimitTheArcIsAsLargeAsThePiecesAllow)
{
    const std::vector<std::vector<Vec2>> limited = roundBendsPerPiece(BEND, MAX_DEVIATION);
    const std::vector<std::vector<Vec2>> round =
      roundBendsPerPiece(BEND, roadGlow::getMaxDeviation(roadGlow::MAX_SMOOTH_STAGE));
    BOOST_TEST_REQUIRE(round[0].size() > 2u);
    BOOST_TEST(getDistance(round[0].back(), BEND[0][1]) > getDistance(limited[0].back(), BEND[0][1]));
    BOOST_TEST((round[0].back() == round[1].front()));
}

BOOST_AUTO_TEST_CASE(RoundingDoesNotDependOnTheDirectionOfThePieces)
{
    const std::vector<Piece> reversed = {{BEND[1][1], BEND[1][0]}, {BEND[0][1], BEND[0][0]}};
    const std::vector<std::vector<Vec2>> lines = roundBendsPerPiece(BEND, MAX_DEVIATION);
    const std::vector<std::vector<Vec2>> linesReversed = roundBendsPerPiece(reversed, MAX_DEVIATION);
    BOOST_TEST_REQUIRE(linesReversed[0].size() > 2u);
    BOOST_TEST(getDistance(linesReversed[0].back(), lines[0].back()) < SAME_POINT);
}

BOOST_AUTO_TEST_CASE(StraightRoadsAndForksKeepTheirNodes)
{
    // Straight on: nothing to round
    const std::vector<Piece> straight = {{{{{-2.f * HALF_NODE, 0.f}}, {{0.f, 0.f}}}},
                                         {{{{0.f, 0.f}}, {{2.f * HALF_NODE, 0.f}}}}};
    for(const std::vector<Vec2>& line : roundBendsPerPiece(straight, MAX_DEVIATION))
        BOOST_TEST(line.size() == 2u);
    // Three pieces at a flag: the light keeps meeting at the node
    std::vector<Piece> fork = BEND;
    fork.push_back({{{{0.f, 0.f}}, {{-HALF_NODE, ROW}}}});
    for(const std::vector<Vec2>& line : roundBendsPerPiece(fork, MAX_DEVIATION))
        BOOST_TEST(line.size() == 2u);
}

BOOST_AUTO_TEST_CASE(LinesTurnLittleAtTheirJoins)
{
    // Each straight step of an arc turns by at most a quarter of the bend. Without a limit at the bend of BEND (a turn
    // of 45 degrees) and at the sharpest bend of the grid (back to the neighbour up left: 135 degrees).
    const float degree = std::acos(-1.f) / 180.f;
    const std::vector<Piece> sharp = {BEND[0], {{{{0.f, 0.f}}, {{-HALF_NODE, ROW}}}}};
    for(const auto& [pieces, bendTurn] : {std::pair{BEND, 45.f * degree}, std::pair{sharp, 135.f * degree}})
    {
        for(const std::vector<Vec2>& line :
            roundBendsPerPiece(pieces, roadGlow::getMaxDeviation(roadGlow::MAX_SMOOTH_STAGE)))
        {
            BOOST_TEST_REQUIRE(line.size() > 2u);
            for(size_t k = 1; k + 1 < line.size(); k++)
            {
                const float in = std::atan2(line[k][1] - line[k - 1][1], line[k][0] - line[k - 1][0]);
                const float out = std::atan2(line[k + 1][1] - line[k][1], line[k + 1][0] - line[k][0]);
                const float turn = std::abs(std::remainder(out - in, 360.f * degree));
                // (every join inside a line is a turn: no points on a straight part)
                BOOST_TEST(turn > 0.1f * degree);
                BOOST_TEST(turn <= (bendTurn / 4.f) + (0.1f * degree));
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(ArcsMoveWithTheView)
{
    // Scrolling moves the pieces by whole pixels far from the origin: the arcs move with them and keep their shape,
    // so the light does not shimmer while the view moves
    const std::vector<std::vector<Vec2>> lines = roundBendsPerPiece(BEND, MAX_DEVIATION);
    for(const Vec2& shift : {Vec2{{3.f, -1.f}}, Vec2{{-1917.f, 1203.f}}, Vec2{{7681.f, 4319.f}}})
    {
        std::vector<Piece> moved = BEND;
        for(Piece& piece : moved)
        {
            for(Vec2& end : piece)
                end = {{end[0] + shift[0], end[1] + shift[1]}};
        }
        const std::vector<std::vector<Vec2>> movedLines = roundBendsPerPiece(moved, MAX_DEVIATION);
        BOOST_TEST_REQUIRE(movedLines.size() == lines.size());
        for(size_t i = 0; i < lines.size(); i++)
        {
            BOOST_TEST_REQUIRE(movedLines[i].size() == lines[i].size());
            for(size_t k = 0; k < lines[i].size(); k++)
            {
                const Vec2 back = {{movedLines[i][k][0] - shift[0], movedLines[i][k][1] - shift[1]}};
                BOOST_TEST(getDistance(back, lines[i][k]) < SAME_POINT);
            }
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()
