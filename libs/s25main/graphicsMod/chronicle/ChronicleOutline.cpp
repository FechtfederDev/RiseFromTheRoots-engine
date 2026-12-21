// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/chronicle/ChronicleOutline.h"
#include <array>
#include <cmath>

namespace graphicsMod::chronicle {

namespace {
    /// Steps along the edges of the pixels, clockwise on the screen (y down): right, down, left, up
    constexpr std::array<Position, 4> STEPS = {Position(1, 0), Position(0, 1), Position(-1, 0), Position(0, -1)};
    /// The pixels ahead of a corner, right and left of the direction of the walk, as offsets from the corner
    constexpr std::array<Position, 4> AHEAD_RIGHT = {Position(0, 0), Position(-1, 0), Position(-1, -1),
                                                     Position(0, -1)};
    constexpr std::array<Position, 4> AHEAD_LEFT = {Position(0, -1), Position(0, 0), Position(-1, 0), Position(-1, -1)};

    /// Label of the largest 4-connected area per pixel: true inside it
    Mask getLargestArea(const Mask& mask)
    {
        std::vector<int> labels(mask.pixels.size(), -1);
        std::vector<unsigned> sizes;
        std::vector<Position> todo;
        for(unsigned start = 0; start < mask.pixels.size(); start++)
        {
            if(!mask.pixels[start] || labels[start] >= 0)
                continue;
            const auto label = static_cast<int>(sizes.size());
            sizes.push_back(0);
            labels[start] = label;
            todo.emplace_back(start % mask.width, start / mask.width);
            while(!todo.empty())
            {
                const Position pt = todo.back();
                todo.pop_back();
                sizes.back()++;
                for(const Position step : STEPS)
                {
                    const Position next = pt + step;
                    if(!mask.isSet(next.x, next.y))
                        continue;
                    int& nextLabel = labels[(next.y * mask.width) + next.x];
                    if(nextLabel < 0)
                    {
                        nextLabel = label;
                        todo.push_back(next);
                    }
                }
            }
        }
        Mask largest{mask.width, mask.height, std::vector<bool>(mask.pixels.size(), false)};
        if(sizes.empty())
            return largest;
        const auto best = static_cast<int>(std::max_element(sizes.begin(), sizes.end()) - sizes.begin());
        for(unsigned i = 0; i < labels.size(); i++)
            largest.pixels[i] = labels[i] == best;
        return largest;
    }

    /// Corners where the walk around the area turns, starting at the top left corner of its first pixel
    std::vector<PointF> walkAround(const Mask& area)
    {
        const auto first =
          static_cast<unsigned>(std::find(area.pixels.begin(), area.pixels.end(), true) - area.pixels.begin());
        const Position start(first % area.width, first / area.width);
        Position corner = start;
        unsigned dir = 0;
        std::vector<PointF> corners;
        do
        {
            corner += STEPS[dir];
            const Position left = corner + AHEAD_LEFT[dir], right = corner + AHEAD_RIGHT[dir];
            unsigned next = dir;
            if(area.isSet(left.x, left.y))
                next = (dir + 3) % 4;
            else if(!area.isSet(right.x, right.y))
                next = (dir + 1) % 4;
            if(next != dir)
                corners.emplace_back(static_cast<float>(corner.x), static_cast<float>(corner.y));
            dir = next;
        } while(corner != start || dir != 0);
        return corners;
    }

    float getDistanceToSegment(const PointF& p, const PointF& a, const PointF& b)
    {
        const PointF ab = b - a, ap = p - a;
        const float lengthSq = (ab.x * ab.x) + (ab.y * ab.y);
        const float t = lengthSq > 0.f ? std::clamp(((ap.x * ab.x) + (ap.y * ab.y)) / lengthSq, 0.f, 1.f) : 0.f;
        const PointF d = ap - (ab * t);
        return std::sqrt((d.x * d.x) + (d.y * d.y));
    }

    /// Douglas-Peucker: the points of [first, last] that stay, without first and last
    void simplify(const std::vector<PointF>& points, size_t first, size_t last, float tolerance,
                  std::vector<PointF>& out)
    {
        float farthest = 0.f;
        size_t index = first;
        for(size_t i = first + 1; i < last; i++)
        {
            const float distance = getDistanceToSegment(points[i], points[first], points[last]);
            if(distance > farthest)
            {
                farthest = distance;
                index = i;
            }
        }
        if(farthest <= tolerance)
            return;
        simplify(points, first, index, tolerance, out);
        out.push_back(points[index]);
        simplify(points, index, last, tolerance, out);
    }
} // namespace

bool Mask::isSet(int x, int y) const
{
    return x >= 0 && y >= 0 && static_cast<unsigned>(x) < width && static_cast<unsigned>(y) < height
           && pixels[(y * width) + x];
}

std::vector<PointF> traceOutline(const Mask& mask, float tolerance)
{
    const Mask area = getLargestArea(mask);
    if(std::find(area.pixels.begin(), area.pixels.end(), true) == area.pixels.end())
        return {};
    const std::vector<PointF> corners = walkAround(area);
    // Split the closed walk at the corner farthest from the first one, simplify both halves
    size_t farthest = 0;
    float farthestDistance = 0.f;
    for(size_t i = 1; i < corners.size(); i++)
    {
        const PointF d = corners[i] - corners[0];
        const float distance = (d.x * d.x) + (d.y * d.y);
        if(distance > farthestDistance)
        {
            farthestDistance = distance;
            farthest = i;
        }
    }
    std::vector<PointF> closed = corners;
    closed.push_back(corners.front());
    std::vector<PointF> outline{corners.front()};
    simplify(closed, 0, farthest, tolerance, outline);
    outline.push_back(corners[farthest]);
    simplify(closed, farthest, closed.size() - 1, tolerance, outline);
    return outline;
}

} // namespace graphicsMod::chronicle
