// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/course/CourseMap.h"
#include "RttrForeachPt.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/core/DevConfig.h"
#include "graphicsMod/overview/OverviewMap.h"
#include "graphicsMod/overview/OverviewScene.h"
#include "graphicsMod/overview/OverviewSnapshot.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "world/GameWorldBase.h"
#include "gameData/MapConsts.h"
#include "gameData/MinimapConsts.h"
#include "gameData/TerrainDesc.h"
#include "gameData/WorldDescription.h"
#include "s25util/colors.h"
#include <glad/glad.h>
#include <algorithm>
#include <utility>

namespace graphicsMod::gameCourse {

namespace {
    using uiTokens::mix;
    using uiTokens::Rgba;

    /// Shading of even ground (MapNode::shadow)
    constexpr int EVEN_SHADOW = 0x40;
    /// The detailed picture of the ground stands back behind the colours of the players
    constexpr float PICTURE_BRIGHTNESS = 0.78f;
    /// Widths in units of the interface
    constexpr float BORDER_WIDTH = 1.4f;
    constexpr float BORDER_HALO_WIDTH = 3.f;
    constexpr float BUILDING_SIZE = 2.2f;
    constexpr float BUILDING_HALO_SIZE = 3.6f;
    constexpr Rgba HALO(0x12, 0x15, 0x17, 0xb0);
    /// Share of white in the buildings, so they stand out of the land in the same colour
    constexpr float BUILDING_LIGHTNESS = 0.65f;
} // namespace

std::vector<Rgba> getGroundColors(const GameWorldBase& world)
{
    std::vector<Rgba> colors;
    colors.reserve(static_cast<size_t>(world.getSize().x) * world.getSize().y);
    RTTR_FOREACH_PT(MapPoint, world.getSize())
    {
        const MapNode& node = world.getNode(pt);
        const unsigned terrain1 = world.getDescription().get(node.t1).minimapColor;
        const unsigned terrain2 = world.getDescription().get(node.t2).minimapColor;
        Rgba color = mix(uiTokens::fromArgb(terrain1), uiTokens::fromArgb(terrain2), 0.5f);
        const NodalObjectType object = node.obj ? node.obj->getType() : NodalObjectType::Nothing;
        if(object == NodalObjectType::Tree)
            color = uiTokens::fromArgb(TREE_COLOR);
        else if(object == NodalObjectType::Granite)
            color = uiTokens::fromArgb(GRANITE_COLOR);
        const int shade = static_cast<int>(node.shadow) - EVEN_SHADOW;
        const auto shaded = [shade](const uint8_t value) {
            return static_cast<uint8_t>(std::clamp(static_cast<int>(value) + shade, 0, 255));
        };
        colors.push_back(Rgba(shaded(color.r), shaded(color.g), shaded(color.b), 0xff));
    }
    return colors;
}

CourseMap::CourseMap(const GameWorldBase& world, std::vector<Rgba> playerColors)
    : mapSize_(world.getSize()), playerColors_(std::move(playerColors)), groundColors_(getGroundColors(world)),
      land_(std::make_unique<LandFade>(mapSize_, groundColors_, playerColors_))
{
    if(!overview::isShown())
        return;
    ground_ = std::make_unique<overview::Picture>(overview::makeSceneSource(world));
    ground_->startPainting(overview::getUncoveredNodes(world), 0.f);
}

float CourseMap::getAspect() const
{
    return static_cast<float>(mapSize_.x * TR_W) / static_cast<float>(mapSize_.y * TR_H);
}

void CourseMap::updateTexture()
{
    // Two pixels per node side by side, so that every second row stands half a node to the right
    const unsigned rowWidth = mapSize_.x * 2u;
    const std::vector<Rgba>& colors = land_->getNodeColors();
    picture_.resize(colors.size() * 2u, Rgba(0, 0, 0, 0));
    for(uint32_t node = 0; node < colors.size(); ++node)
    {
        const uint32_t y = node / mapSize_.x;
        const uint32_t x = (node % mapSize_.x) * 2u + y % 2u;
        picture_[y * rowWidth + x] = colors[node];
        picture_[y * rowWidth + (x + 1u) % rowWidth] = colors[node];
    }
    static_assert(sizeof(Rgba) == 4, "Uploaded as bytes");
    const bool isNew = !texture_.isValid();
    if(isNew)
        texture_.create();
    VIDEODRIVER.bindTexture(texture_.get());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    const auto width = static_cast<GLsizei>(rowWidth);
    const auto height = static_cast<GLsizei>(mapSize_.y);
    if(isNew)
    {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, picture_.data());
    } else
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, picture_.data());
}

bool CourseMap::drawGround(const uiPainter::RectF& rect)
{
    if(!ground_ || !overview::isShown())
        return false;
    if(ground_->isPainting())
    {
        ground_->update(devConfig::isReproducible());
        if(!ground_->isPainting())
            ground_->finish();
    }
    if(!ground_->getTexture())
        return false;
    uiPainter::texturedRect(rect, uiPainter::RectF(0.f, 0.f, 1.f, 1.f), ground_->getTexture(),
                            mix(Rgba(0, 0, 0, 0xff), Rgba(0xff, 0xff, 0xff, 0xff), PICTURE_BRIGHTNESS));
    return true;
}

void CourseMap::draw(const uiPainter::RectF& rect, const Playback& playback, const unsigned flashLength,
                     const float fadeStep)
{
    const bool hasPicture = drawGround(rect);
    if(hasPicture != isLandLayer_)
    {
        land_ = std::make_unique<LandFade>(mapSize_, hasPicture ? std::vector<Rgba>() : groundColors_, playerColors_);
        isLandLayer_ = hasPicture;
    }
    if(land_->update(playback, flashLength, fadeStep) || !texture_.isValid())
        updateTexture();
    const Rgba white(0xff, 0xff, 0xff, 0xff);
    if(isLandLayer_)
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    uiPainter::texturedRect(rect, uiPainter::RectF(0.f, 0.f, 1.f, 1.f), texture_.get(), white);
    if(isLandLayer_)
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    const PointF origin(rect.left, rect.top);
    const PointF scale(rect.getWidth() / static_cast<float>(mapSize_.x),
                       rect.getHeight() / static_cast<float>(mapSize_.y));
    const auto toScreen = [&origin, &scale](const PointF& pt) {
        return PointF(origin.x + pt.x * scale.x, origin.y + pt.y * scale.y);
    };
    std::vector<uiPainter::Segment> halos, marks;
    for(const LandFade::Border& border : land_->getBorders())
    {
        const BorderPiece& piece = border.piece;
        const PointF from = toScreen(piece.from), to = toScreen(piece.to);
        const Rgba color = overview::getBorderColor(piece, playerColors_);
        halos.push_back({from, to, BORDER_HALO_WIDTH, withAlpha(HALO, border.strength)});
        marks.push_back({from, to, BORDER_WIDTH, withAlpha(color, border.strength)});
    }
    for(const LandFade::Building& building : land_->getBuildings())
    {
        const PointF pos = toScreen(getNodeCentre(building.piece.node, mapSize_));
        const Rgba color = mix(playerColors_[building.piece.owner - 1u], white, BUILDING_LIGHTNESS);
        halos.push_back({pos, pos, BUILDING_HALO_SIZE, withAlpha(HALO, building.strength)});
        marks.push_back({pos, pos, BUILDING_SIZE, withAlpha(color, building.strength)});
    }
    const uiPainter::ScissorScope scissor(rect);
    uiPainter::lines(halos);
    uiPainter::lines(marks);
}

} // namespace graphicsMod::gameCourse
