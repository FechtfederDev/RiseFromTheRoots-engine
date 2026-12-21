// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/roadglow/RoadGlow.h"
#include "RTTR_Assert.h"
#include "graphicsMod/SoftRoads.h"
#include "graphicsMod/core/RoundedPath.h"
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>

namespace graphicsMod::roadGlow {

namespace {
    /// Adds the half arc of a rounded corner to line: from its middle to its start on the piece leaving the node in
    /// direction (dirX, dirY) or back. Two steps, the point between them on the bisector of their angle (at the
    /// sharpest bend of the grid, a turn of 135 degrees, within half a world pixel of the arc even without a limit, far
    /// below the width of the light).
    void addHalfArc(std::vector<Vec2>& line, const roundedPath::Corner& corner, const float dirX, const float dirY,
                    const bool isFromMiddle)
    {
        const Vec2 start = {{corner.node[0] + (dirX * corner.trim), corner.node[1] + (dirY * corner.trim)}};
        // (start - center and mid - center both have the length of the radius: their sum points to the step between)
        const float sumX = start[0] + corner.mid[0] - (2.f * corner.center[0]);
        const float sumY = start[1] + corner.mid[1] - (2.f * corner.center[1]);
        const float scale = corner.radius / std::sqrt((sumX * sumX) + (sumY * sumY));
        const Vec2 between = {{corner.center[0] + (sumX * scale), corner.center[1] + (sumY * scale)}};
        if(isFromMiddle)
            line.insert(line.end(), {corner.mid, between, start});
        else
            line.insert(line.end(), {start, between, corner.mid});
    }
} // namespace

float getMaxDeviation(const unsigned smoothStage)
{
    switch(smoothStage)
    {
        case 0: return 0.f;
        case 1: return softRoads::getMaxDeviation(softRoads::getRound());
        default: return std::numeric_limits<float>::infinity();
    }
}

Lines roundBends(const std::vector<std::array<Vec2, 2>>& pieces, const float maxDeviation)
{
    const std::vector<std::array<int, 2>> next = roundedPath::findContinuations(pieces);
    // Each corner once for both pieces meeting there (the same for both by its construction)
    std::vector<std::array<roundedPath::Corner, 2>> corners(pieces.size());
    Lines lines;
    // (at most three points per end)
    lines.points.reserve(pieces.size() * 6);
    lines.ends.reserve(pieces.size());
    for(size_t i = 0; i < pieces.size(); i++)
    {
        const std::array<Vec2, 2>& piece = pieces[i];
        RTTR_Assert(piece[0] != piece[1]);
        for(unsigned end = 0; end < 2; end++)
        {
            const int j = next[i][end];
            if(j < 0)
                continue;
            const Vec2& node = piece[end];
            const unsigned otherEnd = pieces[j][0] == node ? 0 : 1;
            if(std::cmp_less(j, i))
            {
                corners[i][end] = corners[j][otherEnd];
            } else
            {
                corners[i][end] =
                  roundedPath::makeCornerWithin(node, piece[1 - end], pieces[j][1 - otherEnd], maxDeviation);
            }
        }
        const float dx = piece[1][0] - piece[0][0], dy = piece[1][1] - piece[0][1];
        const float length = std::sqrt((dx * dx) + (dy * dy));
        const float dirX = dx / length, dirY = dy / length;
        if(corners[i][0].rounded)
            addHalfArc(lines.points, corners[i][0], dirX, dirY, true);
        else
            lines.points.push_back(piece[0]);
        if(corners[i][1].rounded)
            addHalfArc(lines.points, corners[i][1], -dirX, -dirY, false);
        else
            lines.points.push_back(piece[1]);
        lines.ends.push_back(lines.points.size());
    }
    return lines;
}

} // namespace graphicsMod::roadGlow
