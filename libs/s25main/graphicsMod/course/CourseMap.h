// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/course/CourseLand.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTokens.h"
#include <vector>

class GameWorldBase;

/// The whole map of a game, uncovered, with the land of the players at one time of its course
namespace graphicsMod::gameCourse {

/// The colour of the ground at each node: the terrain with its shading, trees and rocks
std::vector<uiTokens::Rgba> getGroundColors(const GameWorldBase& world);

class CourseMap
{
public:
    CourseMap(const GameWorldBase& world, std::vector<uiTokens::Rgba> playerColors);

    /// Width of the map over its height as the game shows it
    float getAspect() const;
    /// Draws the map at the time of playback into rect. The land fades over to it by fadeStep, see LandFade::update.
    void draw(const uiPainter::RectF& rect, const Playback& playback, unsigned flashLength, float fadeStep);

private:
    void updateTexture();

    const MapExtent mapSize_;
    const std::vector<uiTokens::Rgba> playerColors_;
    LandFade land_;
    std::vector<uiTokens::Rgba> picture_;
    gl::Texture texture_;
};

} // namespace graphicsMod::gameCourse
