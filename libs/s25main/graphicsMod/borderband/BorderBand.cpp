// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/borderband/BorderBand.h"
#include "RTTR_Assert.h"
#include "graphicsMod/core/MathHelpers.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <unordered_map>

namespace graphicsMod::borderBand {

namespace {
    /// The ends of the line of a stone between two nodes lie within this many pixels of the stones on the nodes: its
    /// foot and its way to the neighbour are rounded to whole pixels
    constexpr long NODE_MATCH_PIXELS = 2;
    /// Largest turn of the band within one straight piece of a rounded corner (15 degrees): the round joins between
    /// the pieces hide it
    constexpr float MAX_PIECE_TURN = math::PI / 12.f;
    /// Largest distance of the curve of a rounded corner from its node as a share of the radius of the band, so the
    /// band stays on the border: sharp corners are rounded closer to the node
    constexpr float MAX_CORNER_OFFSET = 0.5f;
    /// The middle of the curve lies this share of the sum of the ways from the node to its ends from the node
    constexpr float CURVE_MIDDLE_SHARE = 0.25f;
    /// Shortest sum of the ways to the ends of a corner in pixels (the lines of a corner never point back)
    constexpr float MIN_CORNER_SUM = 1e-3f;
    /// Smallest turn of the band at a node in radians (about one degree) that is rounded
    constexpr float MIN_CORNER_TURN = 0.02f;

    bool isPoint(const Stone& stone) { return stone.dx == 0.f && stone.dy == 0.f; }

    std::int64_t getPixelKey(const long x, const long y)
    {
        return (static_cast<std::int64_t>(x) * (std::int64_t(1) << 32)) + static_cast<std::uint32_t>(y);
    }

    /// The stones on the nodes by their pixel, to find those at the ends of the lines of the stones
    class NodeStones
    {
    public:
        explicit NodeStones(const std::vector<Stone>& stones) : stones_(stones)
        {
            for(size_t i = 0; i < stones.size(); i++)
            {
                if(isPoint(stones[i]))
                    byPixel_.emplace(getPixelKey(std::lround(stones[i].x), std::lround(stones[i].y)), i);
            }
        }

        /// The index of the stone on a node of color within NODE_MATCH_PIXELS of (x, y), if there is one
        std::optional<size_t> find(const float x, const float y, const unsigned color) const
        {
            const long px = std::lround(x), py = std::lround(y);
            for(long oy = -NODE_MATCH_PIXELS; oy <= NODE_MATCH_PIXELS; oy++)
            {
                for(long ox = -NODE_MATCH_PIXELS; ox <= NODE_MATCH_PIXELS; ox++)
                {
                    const auto it = byPixel_.find(getPixelKey(px + ox, py + oy));
                    if(it != byPixel_.end() && stones_[it->second].color == color)
                        return it->second;
                }
            }
            return std::nullopt;
        }

    private:
        const std::vector<Stone>& stones_;
        std::unordered_map<std::int64_t, size_t> byPixel_;
    };

    /// The straight piece of the band from (x1, y1) to (x2, y2) of color
    Stone getPiece(const float x1, const float y1, const float x2, const float y2, const unsigned color)
    {
        return Stone{(x1 + x2) / 2.f, (y1 + y2) / 2.f, (x2 - x1) / 2.f, (y2 - y1) / 2.f, color};
    }

    /// Adds the rounded corner of the band at node from the middle of the line `from` to the middle of the line `to`
    void addCorner(std::vector<Stone>& out, const Stone& node, const Stone& from, const Stone& to, const float radius)
    {
        const float ax = from.x - node.x, ay = from.y - node.y;
        const float bx = to.x - node.x, by = to.y - node.y;
        const float lengthA = std::hypot(ax, ay), lengthB = std::hypot(bx, by);
        RTTR_Assert(lengthA > 0.f && lengthB > 0.f);
        // Sharp corners are cut shorter, so the middle of the curve stays near the node
        const float sumLength = std::max(std::hypot(ax + bx, ay + by), MIN_CORNER_SUM);
        const float cut = std::min(1.f, MAX_CORNER_OFFSET * radius / (CURVE_MIDDLE_SHARE * sumLength));
        const float startX = node.x + (ax * cut), startY = node.y + (ay * cut);
        const float endX = node.x + (bx * cut), endY = node.y + (by * cut);
        if(cut < 1.f)
            out.push_back(getPiece(from.x, from.y, startX, startY, node.color));
        // The curve turns from the way into the node (u) to the way out of it (v) in pieces of equal turn: a piece
        // ends where the curve runs in the direction w turned that far from u, at t of cross(u + t (v - u), w) = 0
        const float ux = -ax, uy = -ay, vx = bx, vy = by;
        const float turn = std::acos(std::clamp(((ux * vx) + (uy * vy)) / (lengthA * lengthB), -1.f, 1.f));
        const float sign = ((ux * vy) - (uy * vx)) < 0.f ? -1.f : 1.f;
        const auto numPieces = std::max(1, static_cast<int>(std::ceil(turn / MAX_PIECE_TURN)));
        float prevX = startX, prevY = startY;
        for(int i = 1; i <= numPieces; i++)
        {
            float t = 1.f;
            if(i < numPieces)
            {
                const float angle = sign * turn * static_cast<float>(i) / static_cast<float>(numPieces);
                const float wx = ((ux * std::cos(angle)) - (uy * std::sin(angle))) / lengthA;
                const float wy = ((ux * std::sin(angle)) + (uy * std::cos(angle))) / lengthA;
                const float crossU = (ux * wy) - (uy * wx), crossV = (vx * wy) - (vy * wx);
                t = crossU / (crossU - crossV);
            }
            const float w0 = (1.f - t) * (1.f - t), w1 = 2.f * t * (1.f - t), w2 = t * t;
            const float x = (w0 * startX) + (w1 * node.x) + (w2 * endX);
            const float y = (w0 * startY) + (w1 * node.y) + (w2 * endY);
            out.push_back(getPiece(prevX, prevY, x, y, node.color));
            // A round join to the next piece
            if(i < numPieces)
                out.push_back(Stone{x, y, 0.f, 0.f, node.color});
            prevX = x;
            prevY = y;
        }
        if(cut < 1.f)
            out.push_back(getPiece(endX, endY, to.x, to.y, node.color));
    }
} // namespace

std::vector<Stone> roundCorners(const std::vector<Stone>& stones, const float radius)
{
    RTTR_Assert(radius > 0.f);
    const NodeStones nodes(stones);
    // The lines meeting at each stone on a node (the first two of them) and the stones on the nodes at the ends of
    // each line
    std::vector<unsigned> numLinesAt(stones.size(), 0u);
    std::vector<std::array<size_t, 2>> linesAt(stones.size());
    std::vector<std::array<std::optional<size_t>, 2>> nodesOf(stones.size());
    constexpr std::array<float, 2> SIDES = {-1.f, 1.f};
    for(size_t i = 0; i < stones.size(); i++)
    {
        const Stone& line = stones[i];
        if(isPoint(line))
            continue;
        for(size_t end = 0; end < SIDES.size(); end++)
        {
            nodesOf[i][end] = nodes.find(line.x + (SIDES[end] * line.dx), line.y + (SIDES[end] * line.dy), line.color);
            if(!nodesOf[i][end])
                continue;
            const size_t node = *nodesOf[i][end];
            if(numLinesAt[node] < linesAt[node].size())
                linesAt[node][numLinesAt[node]] = i;
            numLinesAt[node]++;
        }
    }
    const auto isCorner = [&](const std::optional<size_t>& node) {
        if(!node || numLinesAt[*node] != 2u)
            return false;
        // A band running straight through the node has no corner to round
        const Stone& at = stones[*node];
        const Stone &a = stones[linesAt[*node][0]], &b = stones[linesAt[*node][1]];
        const float ax = a.x - at.x, ay = a.y - at.y, bx = b.x - at.x, by = b.y - at.y;
        const float turn = std::atan2(std::abs((ax * by) - (ay * bx)), -((ax * bx) + (ay * by)));
        return turn > MIN_CORNER_TURN;
    };

    std::vector<Stone> out;
    out.reserve(stones.size());
    for(size_t i = 0; i < stones.size(); i++)
    {
        const Stone& stone = stones[i];
        if(isPoint(stone))
        {
            if(isCorner(i))
                addCorner(out, stone, stones[linesAt[i][0]], stones[linesAt[i][1]], radius);
            else
                out.push_back(stone);
        } else if(!isCorner(nodesOf[i][0]) && !isCorner(nodesOf[i][1]))
            out.push_back(stone);
        else
        {
            // The halves of the line towards nodes that are no corners stay straight, the others are in the curves
            for(size_t end = 0; end < SIDES.size(); end++)
            {
                if(!isCorner(nodesOf[i][end]))
                {
                    out.push_back(getPiece(stone.x, stone.y, stone.x + (SIDES[end] * stone.dx),
                                           stone.y + (SIDES[end] * stone.dy), stone.color));
                }
            }
        }
    }
    return out;
}

} // namespace graphicsMod::borderBand
