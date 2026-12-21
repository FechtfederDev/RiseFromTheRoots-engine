// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "TriangleBorder.h"
#include "Glsl.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace graphicsMod::triangleBorder {

namespace {
    const graphicsMod::glsl::Source GLSL("core/glsl/TriangleBorder.glsl");
} // namespace

unsigned getRays(unsigned width, unsigned height, const std::vector<bool>& inside, unsigned x, unsigned y)
{
    if(inside.size() != 2u * width * height)
        throw std::invalid_argument("triangleBorder::getRays: need 2 triangles per node");
    // Neighbours as in RttR: odd rows shifted half a node to the right
    const auto node = [&](int dx, int dy) {
        const unsigned ny = (y + height + dy) % height;
        // (x of the neighbour above or below: odd rows lie to the right)
        const int shift = dy == 0 ? 0 : ((y & 1u) ? (dx > 0 ? 1 : 0) : (dx > 0 ? 0 : -1));
        const int nx = static_cast<int>(x) + (dy == 0 ? dx : shift);
        return ((static_cast<unsigned>(nx + static_cast<int>(width)) % width) + ny * width) * 2u;
    };
    // Triangles in the sectors between direction k and k + 1: (node, south east, east), (node, south west, south
    // east), the second of the west node, the first and second of the north west node, the first of the north east
    const std::array<bool, NUM_NODE_DIRECTIONS> sector = {{inside[node(0, 0) + 1], inside[node(0, 0)],
                                                           inside[node(-1, 0) + 1], inside[node(-1, -1)],
                                                           inside[node(-1, -1) + 1], inside[node(1, -1)]}};
    unsigned rays = 0;
    for(unsigned k = 0; k < NUM_NODE_DIRECTIONS; k++)
    {
        if(sector[(k + NUM_NODE_DIRECTIONS - 1) % NUM_NODE_DIRECTIONS] != sector[k])
            rays |= 1u << k;
    }
    return rays;
}

float getSignedDistance(bool secondTriangle, bool inside, const std::array<unsigned, 3>& rays,
                        const std::array<float, 3>& bary, float nodeRadius)
{
    constexpr float row = 0.8660254f;
    static constexpr std::array<std::array<float, 2>, NUM_NODE_DIRECTIONS> dirs = {
      {{{1.f, 0.f}}, {{0.5f, row}}, {{-0.5f, row}}, {{-1.f, 0.f}}, {{-0.5f, -row}}, {{0.5f, -row}}}};
    const std::array<std::array<float, 2>, 3> corners =
      secondTriangle ? std::array<std::array<float, 2>, 3>{{{{0.f, 0.f}}, {{0.5f, row}}, {{1.f, 0.f}}}} :
                       std::array<std::array<float, 2>, 3>{{{{0.f, 0.f}}, {{-0.5f, row}}, {{0.5f, row}}}};
    const float px = bary[1] * corners[1][0] + bary[2] * corners[2][0];
    const float py = bary[1] * corners[1][1] + bary[2] * corners[2][1];
    float d = 2.f, node = 2.f;
    for(unsigned c = 0; c < 3; c++)
    {
        const float rx = px - corners[c][0], ry = py - corners[c][1];
        if(rays[c])
            node = std::min(node, std::hypot(rx, ry));
        for(unsigned k = 0; k < NUM_NODE_DIRECTIONS; k++)
        {
            if(!(rays[c] & (1u << k)))
                continue;
            const float t = std::clamp(rx * dirs[k][0] + ry * dirs[k][1], 0.f, 1.f);
            d = std::min(d, std::hypot(rx - t * dirs[k][0], ry - t * dirs[k][1]));
        }
    }
    return std::min(inside ? d : -d, node - nodeRadius);
}

const char* getGlsl()
{
    return GLSL;
}

} // namespace graphicsMod::triangleBorder
