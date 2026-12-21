// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <cstddef>
#include <vector>

/// The light of the roads in the map look of the far view (graphics mod) with its bends rounded. The map look draws
/// the light of every piece of road from node to node as a line with a round light at both ends, so it bends at a node
/// with a hard corner and zigzags along a road that crosses the grid aslant. Rounded, it follows an arc past every node
/// where exactly two pieces meet, flags included, the arcs of the soft roads (graphicsMod/SoftRoads) at the same limit.
/// Display only; with the setting "map_look_roads_smooth" at 0 the light keeps its corners.
namespace graphicsMod::roadGlow {

using Vec2 = std::array<float, 2>;

/// Highest stage of the setting map_look_roads_smooth
constexpr unsigned MAX_SMOOTH_STAGE = 2;

/// How far the light of the roads may leave a node to round a bend at a stage of map_look_roads_smooth, in world
/// pixels: none at 0 (corners), at 1 as far as the soft roads at their setting roads_round, no limit at 2 (the largest
/// arc the pieces allow)
float getMaxDeviation(unsigned smoothStage);

/// Middle lines of the light, one per piece: the points of all lines one after the other, line i from
/// points[i == 0 ? 0 : ends[i - 1]] to one before points[ends[i]]
struct Lines
{
    std::vector<Vec2> points;
    std::vector<size_t> ends;
};

/// The middle lines of the light of pieces of road (from, to) in world pixels, none of length 0: one line per piece
/// from its from to its to. Where exactly two pieces meet at a node at an angle the lines follow an arc within
/// maxDeviation of the node and meet exactly in its middle, in two straight steps per half arc (each turning by a
/// quarter of the bend); a piece without bends is its two ends.
Lines roundBends(const std::vector<std::array<Vec2, 2>>& pieces, float maxDeviation);

} // namespace graphicsMod::roadGlow
