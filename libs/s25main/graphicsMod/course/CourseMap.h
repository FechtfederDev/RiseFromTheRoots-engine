// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/course/GameCourse.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTokens.h"
#include <cstdint>
#include <vector>

class GameWorldBase;

/// The whole map of a game, uncovered, with the land of the players at one time of its course
namespace graphicsMod::gameCourse {

/// A piece of the line between two territories, in nodes from the top left corner of the map: every second row stands
/// half a node to the right, the centre of the first node is at (0.5, 0.5)
struct BorderPiece
{
    PointF from, to;
    /// The owners at its sides, the lower one first (0 nobody)
    uint8_t ownerA, ownerB;
};
/// The borders through the middle between the nodes, not across the edges of the map
std::vector<BorderPiece> getBorderPieces(const std::vector<uint8_t>& land, const MapExtent& mapSize);
/// The centre of a node in the same units
PointF getNodeCentre(uint32_t node, const MapExtent& mapSize);

/// The colour of the ground at each node: the terrain with its shading, trees and rocks
std::vector<uiTokens::Rgba> getGroundColors(const GameWorldBase& world);
/// The picture of the map, two pixels per node side by side, so that every second row stands half a node to the right:
/// the ground dimmed and the land in the colours of the players, brighter for the time flashLength after it changed
/// its owner
std::vector<uiTokens::Rgba> paintMap(const std::vector<uiTokens::Rgba>& ground, const Playback& playback,
                                     const MapExtent& mapSize, const std::vector<uiTokens::Rgba>& playerColors,
                                     unsigned flashLength);

class CourseMap
{
public:
    CourseMap(const GameWorldBase& world, std::vector<uiTokens::Rgba> playerColors);

    /// Width of the map over its height as the game shows it
    float getAspect() const;
    /// Draws the map at the time of playback into rect
    void draw(const uiPainter::RectF& rect, const Playback& playback, unsigned flashLength);

private:
    void updateTexture(const Playback& playback, unsigned flashLength);

    const MapExtent mapSize_;
    const std::vector<uiTokens::Rgba> playerColors_;
    const std::vector<uiTokens::Rgba> ground_;
    gl::Texture texture_;
    /// The land the borders are of and the time the texture shows
    std::vector<uint8_t> land_;
    std::vector<BorderPiece> borders_;
    unsigned textureGF_ = 0;
};

} // namespace graphicsMod::gameCourse
