// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <vector>

/// The band of light of the borders in the map look of the far view (graphics mod) with round corners. The world view
/// draws a boundary stone on every node of a border and one between each two of its nodes. In the glow of the map look
/// a stone on a node is a round light and one between two nodes a line from the one to the other, so the band bends
/// at a node with a hard corner. Rounded, it follows a curve from the middle of the one line past the node to the
/// middle of the other (a quadratic B-spline through the stones between the nodes), drawn as straight pieces with round
/// joins. Display only; with the setting "map_look_border_smooth" at 0 the band keeps its corners.
namespace graphicsMod::borderBand {

/// A stone of a border or a piece of its band in world pixels of the view: a line from (x - dx, y - dy) to
/// (x + dx, y + dy), a point (a round light) for dx = dy = 0, of the player with color
struct Stone
{
    float x, y, dx, dy;
    unsigned color;
};

/// The pieces of the band of the stones with its corners rounded, its light reaching radius world pixels from its
/// middle line: where the lines of two stones between nodes meet at a stone on a node of the same player and no other
/// line does, the band follows the curve past that node. It keeps its width, passes every stone between two nodes and
/// passes the node within half the radius. Ends and forks of a border stay as they are.
std::vector<Stone> roundCorners(const std::vector<Stone>& stones, float radius);

} // namespace graphicsMod::borderBand
