// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "RTTR_Assert.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/borderband/BorderBand.h"
#include "graphicsMod/maplook/MapLook.internal.h"
#include "graphicsMod/roadglow/RoadGlow.h"
#include "helpers/containerUtils.h"
#include <glad/glad.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace graphicsMod::mapLook::detail {

namespace {
    /// Half the width of the body of a road in world pixels (its quads reach 3 to 4 pixels from the line)
    constexpr float ROAD_BODY_RADIUS = 4.f;
    /// Side of the texture of a light in texels
    constexpr unsigned LIGHT_TEXTURE_SIDE = 64;
    /// Texture coordinate of the middle of the light texture: a line light reads the fall off across it there
    constexpr float LIGHT_MIDDLE = 0.5f;

    std::array<float, 3> toColour(const unsigned color)
    {
        constexpr float byteMax = 255.f;
        return {static_cast<float>((color >> 16) & 0xFF) / byteMax, static_cast<float>((color >> 8) & 0xFF) / byteMax,
                static_cast<float>(color & 0xFF) / byteMax};
    }

    /// Adds the quad of a light to the arrays of s: a point (dx = dy = 0) samples the whole light texture, a line from
    /// (x - dx, y - dy) to (x + dx, y + dy) its fall off across the middle row
    void addLightQuad(State& s, const Light& light, const std::array<GLubyte, 4>& color)
    {
        constexpr std::array<std::array<float, 2>, 4> corners = {{{-1.f, -1.f}, {1.f, -1.f}, {1.f, 1.f}, {-1.f, 1.f}}};
        const float length = std::hypot(light.dx, light.dy);
        for(const auto& corner : corners)
        {
            if(length > 0.f)
            {
                // Along the line from one end to the other, across it within the radius
                const float nx = -light.dy / length * light.radius, ny = light.dx / length * light.radius;
                s.vertices.push_back(light.x + (corner[0] * light.dx) + (corner[1] * nx));
                s.vertices.push_back(light.y + (corner[0] * light.dy) + (corner[1] * ny));
                s.texCoords.push_back((corner[1] + 1.f) / 2.f);
                s.texCoords.push_back(LIGHT_MIDDLE);
            } else
            {
                s.vertices.push_back(light.x + (corner[0] * light.radius));
                s.vertices.push_back(light.y + (corner[1] * light.radius));
                s.texCoords.push_back((corner[0] + 1.f) / 2.f);
                s.texCoords.push_back((corner[1] + 1.f) / 2.f);
            }
            s.colors.insert(s.colors.end(), color.begin(), color.end());
        }
    }

    /// Draws the quads in the arrays of s with the light texture, the brightest one of a pixel counts
    void drawLightQuads(const Gl& g, State& s)
    {
        if(s.vertices.empty())
            return;
        glBindTexture(GL_TEXTURE_2D, g.light.get());
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glEnableClientState(GL_COLOR_ARRAY);
        glVertexPointer(2, GL_FLOAT, 0, s.vertices.data());
        glTexCoordPointer(2, GL_FLOAT, 0, s.texCoords.data());
        glColorPointer(4, GL_UNSIGNED_BYTE, 0, s.colors.data());
        glDrawArrays(GL_QUADS, 0, static_cast<GLsizei>(s.vertices.size() / 2u));
        glDisableClientState(GL_COLOR_ARRAY);
        s.vertices.clear();
        s.texCoords.clear();
        s.colors.clear();
    }

    std::array<GLubyte, 4> toBytes(const float r, const float g, const float b)
    {
        const auto byte = [](float value) {
            return static_cast<GLubyte>(std::lround(std::clamp(value, 0.f, 1.f) * 255.f));
        };
        return {byte(r), byte(g), byte(b), 255u};
    }

    /// The lights with the corners of the bands of the borders rounded (borderBand)
    std::vector<Light> getRoundedLights(const std::vector<Light>& lights)
    {
        std::vector<Light> rounded;
        std::vector<borderBand::Stone> stones;
        for(const Light& light : lights)
        {
            if(light.isBorder)
                stones.push_back(borderBand::Stone{light.x, light.y, light.dx, light.dy, light.color});
            else
                rounded.push_back(light);
        }
        for(const borderBand::Stone& piece : borderBand::roundCorners(stones, STONE_RADIUS))
        {
            rounded.push_back(Light{.x = piece.x,
                                    .y = piece.y,
                                    .dx = piece.dx,
                                    .dy = piece.dy,
                                    .radius = STONE_RADIUS,
                                    .strength = STONE_GLOW,
                                    .color = piece.color,
                                    .isBorder = true});
        }
        return rounded;
    }

    /// The pieces of road of a frame with a length, in pixels of the drawing (the map offset taken off), and the share
    /// of the light of each
    struct RoadPieces
    {
        std::vector<std::array<roadGlow::Vec2, 2>> ends;
        std::vector<float> lightShares;
        std::vector<float> widthShares;
    };

    RoadPieces getRoadPieces(const State& s)
    {
        const auto offsetX = static_cast<float>(s.mapOffset.x), offsetY = static_cast<float>(s.mapOffset.y);
        RoadPieces pieces;
        pieces.ends.reserve(s.roads.size());
        pieces.lightShares.reserve(s.roads.size());
        pieces.widthShares.reserve(s.roads.size());
        for(const RoadPiece& road : s.roads)
        {
            if(road.x1 == road.x2 && road.y1 == road.y2)
                continue;
            pieces.ends.push_back({{{road.x1 - offsetX, road.y1 - offsetY}, {road.x2 - offsetX, road.y2 - offsetY}}});
            pieces.lightShares.push_back(road.lightShare);
            pieces.widthShares.push_back(road.widthShare);
        }
        return pieces;
    }

    /// How far a straight light must reach past the join of a line at `at` (from `from`, on to `to`) in units of its
    /// half width so that the turn there leaves no gap on its outside: the tangent of half the turn, at most 1
    float getJoinReach(const roadGlow::Vec2& from, const roadGlow::Vec2& at, const roadGlow::Vec2& to)
    {
        const float inX = at[0] - from[0], inY = at[1] - from[1], outX = to[0] - at[0], outY = to[1] - at[1];
        const float cross = std::abs((inX * outY) - (inY * outX));
        const float lengths = std::sqrt(((inX * inX) + (inY * inY)) * ((outX * outX) + (outY * outY)));
        const float dot = (inX * outX) + (inY * outY);
        // (tan(turn / 2) = sin / (1 + cos); a turn of 90 degrees and more reaches on by the half width)
        return lengths + dot > cross ? cross / (lengths + dot) : 1.f;
    }

    /// Adds a line light along the middle line of a road (numPoints points from first) to the arrays of s: a straight
    /// light from each point to the next, reaching past the joins inside the line so that a bend there has no gap on
    /// its outside, and a round light at both ends
    void addLineLight(State& s, const roadGlow::Vec2* first, const size_t numPoints, const float radius,
                      const std::array<GLubyte, 4>& color)
    {
        RTTR_Assert(numPoints >= 2);
        const roadGlow::Vec2* const last = first + numPoints - 1;
        for(const roadGlow::Vec2* end : {first, last})
        {
            const Light point{
              .x = (*end)[0], .y = (*end)[1], .dx = 0.f, .dy = 0.f, .radius = radius, .strength = 1.f, .color = 0u};
            addLightQuad(s, point, color);
        }
        for(const roadGlow::Vec2* to = first + 1; to <= last; to++)
        {
            const roadGlow::Vec2& from = *(to - 1);
            const float dx = (*to)[0] - from[0], dy = (*to)[1] - from[1];
            const float length = std::sqrt((dx * dx) + (dy * dy));
            if(!(length > 0.f))
                continue;
            const float before = to - 1 > first ? getJoinReach(*(to - 2), from, *to) * radius : 0.f;
            const float after = to < last ? getJoinReach(from, *to, *(to + 1)) * radius : 0.f;
            const float ux = dx / length, uy = dy / length;
            const float halfLength = (length + before + after) / 2.f;
            const Light piece{.x = from[0] + (ux * (halfLength - before)),
                              .y = from[1] + (uy * (halfLength - before)),
                              .dx = ux * halfLength,
                              .dy = uy * halfLength,
                              .radius = radius,
                              .strength = 1.f,
                              .color = 0u};
            addLightQuad(s, piece, color);
        }
    }

    /// The light of the roads with their bends rounded (roadGlow) into the arrays of s, along their middle lines
    void addRoundedRoadLights(State& s, const float maxDeviation)
    {
        const RoadPieces pieces = getRoadPieces(s);
        const roadGlow::Lines lines = roadGlow::roundBends(pieces.ends, maxDeviation);
        size_t first = 0;
        for(size_t i = 0; i < lines.ends.size(); i++)
        {
            const auto light = toBytes(0.f, 0.f, pieces.lightShares[i] / s.roadLightScale);
            addLineLight(s, &lines.points[first], lines.ends[i] - first, s.roadLightRadius * pieces.widthShares[i],
                         light);
            first = lines.ends[i];
        }
    }
} // namespace

void createLightTexture(Gl& g)
{
    std::vector<GLubyte> texels(static_cast<size_t>(LIGHT_TEXTURE_SIDE) * LIGHT_TEXTURE_SIDE * 4u);
    const float half = static_cast<float>(LIGHT_TEXTURE_SIDE) / 2.f;
    for(unsigned y = 0; y < LIGHT_TEXTURE_SIDE; y++)
    {
        for(unsigned x = 0; x < LIGHT_TEXTURE_SIDE; x++)
        {
            const float dx = (static_cast<float>(x) + 0.5f - half) / half;
            const float dy = (static_cast<float>(y) + 0.5f - half) / half;
            const float rim = std::max(1.f - ((dx * dx) + (dy * dy)), 0.f);
            const auto value = static_cast<GLubyte>(std::lround(rim * rim * 255.f));
            const size_t texel = ((static_cast<size_t>(y) * LIGHT_TEXTURE_SIDE) + x) * 4u;
            std::fill_n(texels.begin() + static_cast<std::ptrdiff_t>(texel), 4, value);
        }
    }
    g.light.create();
    glBindTexture(GL_TEXTURE_2D, g.light.get());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, LIGHT_TEXTURE_SIDE, LIGHT_TEXTURE_SIDE, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                 texels.data());
    glBindTexture(GL_TEXTURE_2D, 0);
}

Colours getLightColours(const std::vector<Light>& lights)
{
    Colours colours;
    std::vector<unsigned> seen;
    for(const Light& light : lights)
    {
        if(helpers::contains(seen, light.color))
            continue;
        seen.push_back(light.color);
        colours.push_back(toColour(light.color));
    }
    return colours;
}

void drawGlow(const Gl& g, State& s, const float glow)
{
    const auto addQuads = [&s, glow](const std::vector<Light>& lights) {
        for(const Light& light : lights)
        {
            const auto colour = toColour(light.color);
            const float opacity = std::clamp(glow * light.strength, 0.f, 1.f);
            addLightQuad(s, light, toBytes(colour[0] * opacity, colour[1] * opacity, colour[2] * opacity));
        }
    };
    if(reg::value(reg::Key::map_look_border_smooth) > 0)
        addQuads(getRoundedLights(s.lights));
    else
        addQuads(s.lights);
    drawLightQuads(g, s);
}

void drawRoads(const Gl& g, State& s)
{
    const float maxDeviation =
      roadGlow::getMaxDeviation(static_cast<unsigned>(reg::value(reg::Key::map_look_roads_smooth)));
    const bool isRounded = maxDeviation > 0.f;
    if(isRounded)
        addRoundedRoadLights(s, maxDeviation);
    for(const RoadPiece& road : s.roads)
    {
        Light piece{};
        piece.x = ((road.x1 + road.x2) / 2.f) - static_cast<float>(s.mapOffset.x);
        piece.y = ((road.y1 + road.y2) / 2.f) - static_cast<float>(s.mapOffset.y);
        piece.dx = (road.x2 - road.x1) / 2.f;
        piece.dy = (road.y2 - road.y1) / 2.f;
        if(piece.dx == 0.f && piece.dy == 0.f)
            continue;
        piece.radius = ROAD_BODY_RADIUS;
        const size_t body = s.texCoords.size();
        addLightQuad(s, piece, toBytes(0.f, 1.f, 0.f));
        // (the body has no fall off: the middle of the light all across)
        for(size_t k = body; k < s.texCoords.size(); k += 2)
            s.texCoords[k] = LIGHT_MIDDLE;
        if(isRounded)
            continue;
        piece.radius = s.roadLightRadius * road.widthShare;
        const auto light = toBytes(0.f, 0.f, road.lightShare / s.roadLightScale);
        addLightQuad(s, piece, light);
        // Round ends: where pieces meet at an angle the light goes on around the corner
        for(const float side : {-1.f, 1.f})
        {
            const Light end{.x = piece.x + (side * piece.dx),
                            .y = piece.y + (side * piece.dy),
                            .dx = 0.f,
                            .dy = 0.f,
                            .radius = piece.radius,
                            .strength = 1.f,
                            .color = 0u};
            addLightQuad(s, end, light);
        }
    }
    drawLightQuads(g, s);
}

} // namespace graphicsMod::mapLook::detail
