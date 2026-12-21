// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <vector>

/// Paths through map nodes with rounded corners (graphics mod, e.g. waterways, later soft roads).
///
/// A path is made of legs from node to node. Where exactly two legs meet at a node, the corner is replaced by a
/// circular arc tangent to both legs, starting `trim` world pixels before the node. The corner depends only on the node
/// and the two legs meeting there, not on the order or direction in which the legs are given, so every leg can be
/// sampled on its own and adjacent legs meet exactly (same points, same normals) in the middle of the arc.
///
/// Each sample carries a position along the leg in world pixels of the straight leg (0 at the first node, the length of
/// the leg at the second): straight parts keep their distance, along the arc it runs with the true arc length and a
/// short stretch before the arc makes up for the shorter way round the corner. A pattern repeating along the path
/// (dashes) thus keeps its spacing over the rounding, stays anchored to the nodes and does not depend on legs further
/// away (fixed to the world while scrolling, whatever part of the path is visible).
///
/// Game independent: positions in any 2D coordinates (here world pixels).
namespace graphicsMod::roundedPath {

using Vec2 = std::array<float, 2>;

/// Rounded corner at a node where two legs meet
struct Corner
{
    bool rounded = false; ///< false: the legs meet in a point (straight on, too short or not two legs)
    float trim = 0.f;     ///< distance from the node along each leg where the arc starts
    float arcHalf = 0.f;  ///< length of the arc from its start on a leg to its middle
    float radius = 0.f;
    Vec2 node = {{0.f, 0.f}};
    Vec2 mid = {{0.f, 0.f}};      ///< middle of the arc (on the bisector, inside the corner)
    Vec2 center = {{0.f, 0.f}};   ///< center of the arc
    Vec2 bisector = {{0.f, 0.f}}; ///< unit vector from the node into the corner
};

/// Corner at `node` between the legs to the nodes `a` and `b`. `trim` is shortened to at most maxTrimShare of the
/// shorter leg. Order of a and b does not matter (bitwise the same result).
Corner makeCorner(const Vec2& node, const Vec2& a, const Vec2& b, float trim);
/// Largest share of a leg the arc of one corner may take
constexpr float MAX_TRIM_SHARE = 0.35f;
/// Distance of the rounded path from the node (0 if not rounded): trim * tan(turn / 4)
float getDeviation(const Corner& corner);
/// Corner at `node` between the legs to `a` and `b` with the largest arc the legs allow, its trim shortened so that the
/// rounded path stays within maxDeviation of the node (not rounded for maxDeviation <= 0, no limit for infinity)
Corner makeCornerWithin(const Vec2& node, const Vec2& a, const Vec2& b, float maxDeviation);

struct Sample
{
    Vec2 pos;    ///< point on the path
    Vec2 normal; ///< unit normal (left of the direction from `from` to `to`)
    float along; ///< position along the leg in world pixels of the straight leg (see above)
};

/// Samples of the leg from node `from` to node `to`, with the corners at both ends (nullptr or not rounded: the leg
/// starts or ends in the node). arcSteps: pieces per half arc.
std::vector<Sample> sampleLeg(const Vec2& from, const Vec2& to, const Corner* atFrom, const Corner* atTo,
                              unsigned arcSteps = 4);

/// For legs given by their end points: index of the other leg at each end if exactly two legs meet there (by equal
/// position), else -1. Result [leg][0] at the first end, [leg][1] at the second.
std::vector<std::array<int, 2>> findContinuations(const std::vector<std::array<Vec2, 2>>& legs);

/// Convenience for one open polyline: samples of all legs one after the other (the joins appear twice)
std::vector<Sample> roundPolyline(const std::vector<Vec2>& points, float trim, unsigned arcSteps = 4);

} // namespace graphicsMod::roundedPath
