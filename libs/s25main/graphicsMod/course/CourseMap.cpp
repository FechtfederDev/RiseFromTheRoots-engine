// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/course/CourseMap.h"
#include "RTTR_Assert.h"
#include "RttrForeachPt.h"
#include "drivers/VideoDriverWrapper.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "world/GameWorldBase.h"
#include "gameData/MapConsts.h"
#include "gameData/MinimapConsts.h"
#include "gameData/TerrainDesc.h"
#include "gameData/WorldDescription.h"
#include "s25util/colors.h"
#include <glad/glad.h>
#include <algorithm>
#include <array>

namespace graphicsMod::gameCourse {

namespace {
    using uiTokens::mix;
    using uiTokens::Rgba;

    /// Shading of even ground (MapNode::shadow)
    constexpr int EVEN_SHADOW = 0x40;
    /// The ground stands back behind the colours of the players
    constexpr float GROUND_BRIGHTNESS = 0.62f;
    /// Share of the colour of the player on its land, and how much more on land just taken
    constexpr float LAND_OPACITY = 0.46f;
    constexpr float FLASH_OPACITY = 0.44f;
    /// Widths in units of the interface
    constexpr float BORDER_WIDTH = 1.4f;
    constexpr float BORDER_HALO_WIDTH = 3.f;
    constexpr float BUILDING_SIZE = 2.2f;
    constexpr float BUILDING_HALO_SIZE = 3.6f;
    constexpr Rgba HALO(0x12, 0x15, 0x17, 0xb0);
    /// Share of white in the borders and the buildings, so they stand out of the land in the same colour
    constexpr float LINE_LIGHTNESS = 0.35f;
    constexpr float BUILDING_LIGHTNESS = 0.65f;

    PointF halfway(const PointF& a, const PointF& b) { return (a + b) / 2.f; }
} // namespace

PointF getNodeCentre(const uint32_t node, const MapExtent& mapSize)
{
    const uint32_t y = node / mapSize.x;
    return PointF(static_cast<float>(node % mapSize.x) + (y % 2u ? 1.f : 0.5f), static_cast<float>(y) + 0.5f);
}

std::vector<BorderPiece> getBorderPieces(const std::vector<uint8_t>& land, const MapExtent& mapSize)
{
    RTTR_Assert(land.size() == static_cast<size_t>(mapSize.x) * mapSize.y);
    std::vector<BorderPiece> pieces;
    const auto add = [&pieces](const PointF& from, const PointF& to, const uint8_t a, const uint8_t b) {
        pieces.push_back({from, to, std::min(a, b), std::max(a, b)});
    };
    const auto addTriangle = [&](const std::array<uint32_t, 3>& nodes) {
        const std::array<uint8_t, 3> owners = {land[nodes[0]], land[nodes[1]], land[nodes[2]]};
        if(owners[0] == owners[1] && owners[1] == owners[2])
            return;
        const std::array<PointF, 3> points = {getNodeCentre(nodes[0], mapSize), getNodeCentre(nodes[1], mapSize),
                                              getNodeCentre(nodes[2], mapSize)};
        for(unsigned i = 0; i < 3; ++i)
        {
            const unsigned j = (i + 1) % 3, k = (i + 2) % 3;
            // The corner that differs from the other two is cut off
            if(owners[j] == owners[k])
            {
                add(halfway(points[i], points[j]), halfway(points[i], points[k]), owners[i], owners[j]);
                return;
            }
        }
        const PointF centre = (points[0] + points[1] + points[2]) / 3.f;
        for(unsigned i = 0; i < 3; ++i)
        {
            const unsigned j = (i + 1) % 3;
            add(halfway(points[i], points[j]), centre, owners[i], owners[j]);
        }
    };
    for(uint32_t y = 0; y + 1u < mapSize.y; ++y)
    {
        for(uint32_t x = 0; x < mapSize.x; ++x)
        {
            const uint32_t node = y * mapSize.x + x;
            // The right one of the two nodes below
            const uint32_t belowX = x + y % 2u;
            const uint32_t below = (y + 1u) * mapSize.x + belowX;
            if(belowX >= 1u && belowX < mapSize.x)
                addTriangle({node, below - 1u, below});
            if(x + 1u < mapSize.x && belowX < mapSize.x)
                addTriangle({node, below, node + 1u});
        }
    }
    return pieces;
}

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

std::vector<Rgba> paintMap(const std::vector<Rgba>& ground, const Playback& playback, const MapExtent& mapSize,
                           const std::vector<Rgba>& playerColors, const unsigned flashLength)
{
    const unsigned width = mapSize.x * 2u;
    RTTR_Assert(ground.size() == playback.getLand().size());
    std::vector<Rgba> picture(ground.size() * 2u, Rgba(0, 0, 0, 0xff));
    for(uint32_t node = 0; node < ground.size(); ++node)
    {
        Rgba color = mix(Rgba(0, 0, 0, 0xff), ground[node], GROUND_BRIGHTNESS);
        if(const uint8_t owner = playback.getLand()[node])
        {
            float opacity = LAND_OPACITY;
            const unsigned changeTime = playback.getChangeTimes()[node];
            const unsigned age = playback.getGF() - changeTime;
            // (land held since the beginning was not just taken)
            if(changeTime > playback.getStartGF() && age < flashLength)
                opacity += FLASH_OPACITY * (1.f - static_cast<float>(age) / static_cast<float>(flashLength));
            color = mix(color, playerColors[owner - 1u], opacity);
        }
        const uint32_t y = node / mapSize.x;
        const uint32_t x = (node % mapSize.x) * 2u + y % 2u;
        picture[y * width + x] = color;
        picture[y * width + (x + 1u) % width] = color;
    }
    return picture;
}

CourseMap::CourseMap(const GameWorldBase& world, std::vector<Rgba> playerColors)
    : mapSize_(world.getSize()), playerColors_(std::move(playerColors)), ground_(getGroundColors(world))
{}

float CourseMap::getAspect() const
{
    return static_cast<float>(mapSize_.x * TR_W) / static_cast<float>(mapSize_.y * TR_H);
}

void CourseMap::updateTexture(const Playback& playback, const unsigned flashLength)
{
    const bool isNew = !texture_.isValid();
    const bool isSameLand = land_ == playback.getLand();
    if(!isNew && isSameLand && textureGF_ == playback.getGF())
        return;
    if(isNew || !isSameLand)
    {
        land_ = playback.getLand();
        borders_ = getBorderPieces(land_, mapSize_);
    }
    textureGF_ = playback.getGF();
    const std::vector<Rgba> picture = paintMap(ground_, playback, mapSize_, playerColors_, flashLength);
    static_assert(sizeof(Rgba) == 4, "Uploaded as bytes");
    if(isNew)
        texture_.create();
    VIDEODRIVER.bindTexture(texture_.get());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    const auto width = static_cast<GLsizei>(mapSize_.x * 2);
    const auto height = static_cast<GLsizei>(mapSize_.y);
    if(isNew)
    {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, picture.data());
    } else
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, picture.data());
}

void CourseMap::draw(const uiPainter::RectF& rect, const Playback& playback, const unsigned flashLength)
{
    updateTexture(playback, flashLength);
    const Rgba white(0xff, 0xff, 0xff, 0xff);
    uiPainter::texturedRect(rect, uiPainter::RectF(0.f, 0.f, 1.f, 1.f), texture_.get(), white);

    const PointF origin(rect.left, rect.top);
    const PointF scale(rect.getWidth() / static_cast<float>(mapSize_.x),
                       rect.getHeight() / static_cast<float>(mapSize_.y));
    const auto toScreen = [&origin, &scale](const PointF& pt) {
        return PointF(origin.x + pt.x * scale.x, origin.y + pt.y * scale.y);
    };
    std::vector<uiPainter::Segment> halos, marks;
    for(const BorderPiece& piece : borders_)
    {
        const PointF from = toScreen(piece.from), to = toScreen(piece.to);
        const Rgba color = piece.ownerA ? uiTokens::TEXT : mix(playerColors_[piece.ownerB - 1u], white, LINE_LIGHTNESS);
        halos.push_back({from, to, BORDER_HALO_WIDTH, HALO});
        marks.push_back({from, to, BORDER_WIDTH, color});
    }
    for(uint32_t node = 0; node < playback.getBuildings().size(); ++node)
    {
        const uint8_t owner = playback.getBuildings()[node];
        if(!owner)
            continue;
        const PointF pos = toScreen(getNodeCentre(node, mapSize_));
        halos.push_back({pos, pos, BUILDING_HALO_SIZE, HALO});
        marks.push_back({pos, pos, BUILDING_SIZE, mix(playerColors_[owner - 1u], white, BUILDING_LIGHTNESS)});
    }
    const uiPainter::ScissorScope scissor(rect);
    uiPainter::lines(halos);
    uiPainter::lines(marks);
}

} // namespace graphicsMod::gameCourse
