// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/course/CourseLand.h"
#include "graphicsMod/overview/OverviewPicture.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTokens.h"
#include <memory>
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
    /// Draws the detailed picture of the ground (setting ui_minimap_picture). False until there is one
    bool drawGround(const uiPainter::RectF& rect);

    const MapExtent mapSize_;
    const std::vector<uiTokens::Rgba> playerColors_;
    const std::vector<uiTokens::Rgba> groundColors_;
    /// The ground as a detailed picture, nullptr without
    std::unique_ptr<overview::Picture> ground_;
    /// The land is drawn as a layer over the detailed picture
    bool isLandLayer_ = false;
    std::unique_ptr<LandFade> land_;
    std::vector<uiTokens::Rgba> picture_;
    gl::Texture texture_;
};

} // namespace graphicsMod::gameCourse
