// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/overview/OverviewMap.h"
#include "GamePlayer.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/core/DevConfig.h"
#include "graphicsMod/overview/OverviewFile.h"
#include "graphicsMod/overview/OverviewHooks.h"
#include "graphicsMod/overview/OverviewScene.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include <algorithm>

namespace graphicsMod::overview {

namespace {
    using uiTokens::Rgba;

    /// The world is read in this many draws, a share in each
    constexpr unsigned DRAWS_PER_SNAPSHOT = 16;
    /// A changed world is painted at most once in this time, borders and roads follow at once
    constexpr unsigned PAINT_INTERVAL_MS = 1000;
    /// The land gets its strength for another size of the map once the size stayed the same for this time
    constexpr unsigned RESIZE_REST_MS = 300;

    /// Below this many screen pixels per node the map is a small one
    constexpr float SMALL_PX_PER_NODE = 1.8f;
    /// Share of the colour of the player on its land
    constexpr float LAND_STRENGTH = 0.28f;
    constexpr float LAND_STRENGTH_SMALL = 0.42f;
    /// Widths in screen pixels
    constexpr float BORDER_WIDTH = 1.5f;
    constexpr float BORDER_HALO = 1.5f;
    constexpr float ROAD_WIDTH_PER_NODE = 0.3f;
    constexpr float MAX_ROAD_WIDTH = 2.2f;
    constexpr float BUILDING_SIZE_PER_NODE = 0.75f;
    constexpr float MIN_BUILDING_SIZE = 2.f, MAX_BUILDING_SIZE = 6.f;
    /// On a small map a building is a single pixel, else dense settlements would be one white area. It has its full
    /// size from the first of these on, its dark rim from the second
    constexpr float FULL_BUILDING_PX_PER_NODE = 2.f, FULL_RIM_PX_PER_NODE = 4.f;
    constexpr float SMALL_ROAD_OPACITY = 0.45f;
    constexpr float ROAD_OPACITY = 0.9f;
    constexpr Rgba HALO(0x12, 0x15, 0x17, 0x90);
    constexpr Rgba ROAD(0xf2, 0xe8, 0xd0, 0xff);
    constexpr Rgba BUILDING(0xff, 0xff, 0xff, 0xff);
    /// Share of white in the borders, so they stand out of the land in the same colour
    constexpr float LINE_LIGHTNESS = 0.35f;

    /// Share of the way from the marks of a small map to the full ones
    float getMarkShare(const float pxPerNode, const float fullPxPerNode)
    {
        return std::clamp((pxPerNode - SMALL_PX_PER_NODE) / (fullPxPerNode - SMALL_PX_PER_NODE), 0.f, 1.f);
    }
} // namespace

OverviewMap::View OverviewMap::getView(const GameWorldViewer& viewer)
{
    View view;
    view.player = viewer.getPlayerId();
    view.isAllVisible = viewer.isAllVisible();
    view.groundDir = getGroundDir();
    return view;
}

OverviewMap::OverviewMap(const GameWorldViewer& viewer)
    : view_(getView(viewer)), mapSize_(viewer.getWorld().getSize()), snapshot_(mapSize_),
      picture_(makeSceneSource(viewer.getWorld())), lastPaintTime_(VIDEODRIVER.getTickCount())
{
    const GameWorldBase& world = viewer.getWorld();
    for(unsigned i = 0; i < world.getNumPlayers(); ++i)
        playerColors_.push_back(uiTokens::fromArgb(world.getPlayer(i).color | 0xFF000000u));
    snapshot_.readAll(viewer);
    updateMarks();
    picture_.startPainting(snapshot_.getNodes(), LAND_STRENGTH);
}

bool OverviewMap::isFor(const GameWorldViewer& viewer) const
{
    return view_ == getView(viewer);
}

BuildingMark getBuildingMark(const float pxPerNode)
{
    const float fullSize = std::clamp(pxPerNode * BUILDING_SIZE_PER_NODE, MIN_BUILDING_SIZE, MAX_BUILDING_SIZE);
    return {1.f + getMarkShare(pxPerNode, FULL_BUILDING_PX_PER_NODE) * (fullSize - 1.f),
            getMarkShare(pxPerNode, FULL_RIM_PX_PER_NODE)};
}

float getRoadOpacity(const float pxPerNode)
{
    return SMALL_ROAD_OPACITY + getMarkShare(pxPerNode, FULL_RIM_PX_PER_NODE) * (ROAD_OPACITY - SMALL_ROAD_OPACITY);
}

Rgba getBorderColor(const gameCourse::BorderPiece& piece, const std::vector<Rgba>& playerColors)
{
    if(piece.ownerA)
        return uiTokens::TEXT;
    return uiTokens::mix(playerColors[piece.ownerB - 1u], Rgba(0xff, 0xff, 0xff, 0xff), LINE_LIGHTNESS);
}

void OverviewMap::updateMarks()
{
    std::vector<uint8_t> land = getKnownLand(snapshot_.getNodes());
    if(land != land_)
    {
        land_ = std::move(land);
        borders_ = gameCourse::getBorderPieces(land_, mapSize_);
        // The edge of the known map is no border
        borders_.erase(
          std::remove_if(borders_.begin(), borders_.end(),
                         [](const gameCourse::BorderPiece& piece) { return piece.ownerB == UNSEEN_OWNER; }),
          borders_.end());
    }
    if(marks_ == snapshot_.getMarks())
        return;
    marks_ = snapshot_.getMarks();
    roads_.clear();
    buildings_.clear();
    const PointF mapSize(static_cast<float>(mapSize_.x), static_cast<float>(mapSize_.y));
    const auto addRoad = [&](const PointF& from, const PointF& step) {
        const PointF to = from + step;
        roads_.push_back({from, to});
        // Across the edge of the map it comes in on the other side
        PointF shift(0.f, 0.f);
        if(to.x < 0.f)
            shift.x = mapSize.x;
        else if(to.x > mapSize.x)
            shift.x = -mapSize.x;
        if(to.y > mapSize.y)
            shift.y = -mapSize.y;
        if(shift.x != 0.f || shift.y != 0.f)
            roads_.push_back({from + shift, to + shift});
    };
    for(uint32_t node = 0; node < marks_.size(); ++node)
    {
        const uint8_t marks = marks_[node];
        if(!marks)
            continue;
        const PointF centre = gameCourse::getNodeCentre(node, mapSize_);
        if(marks & mark::BUILDING)
            buildings_.push_back(centre);
        if(marks & mark::ROAD_EAST)
            addRoad(centre, PointF(1.f, 0.f));
        if(marks & mark::ROAD_SOUTH_EAST)
            addRoad(centre, PointF(0.5f, 1.f));
        if(marks & mark::ROAD_SOUTH_WEST)
            addRoad(centre, PointF(-0.5f, 1.f));
    }
}

void OverviewMap::drawMarks(const uiPainter::RectF& rect, const Shown& shown, const float pxPerNode) const
{
    // Units of the interface per screen pixel
    const float pixel = 1.f / uiPainter::getScale();
    const PointF origin(rect.left, rect.top);
    const PointF scale(rect.getWidth() / static_cast<float>(mapSize_.x),
                       rect.getHeight() / static_cast<float>(mapSize_.y));
    const auto toScreen = [&origin, &scale](const PointF& pt) {
        return PointF(origin.x + pt.x * scale.x, origin.y + pt.y * scale.y);
    };
    const bool isSmall = pxPerNode < SMALL_PX_PER_NODE;
    std::vector<uiPainter::Segment> halos, lines;
    if(shown.territory)
    {
        for(const gameCourse::BorderPiece& piece : borders_)
        {
            const PointF from = toScreen(piece.from), to = toScreen(piece.to);
            const Rgba color = getBorderColor(piece, playerColors_);
            if(!isSmall)
                halos.push_back({from, to, (BORDER_WIDTH + BORDER_HALO) * pixel, HALO});
            lines.push_back({from, to, (isSmall ? 1.f : BORDER_WIDTH) * pixel, color});
        }
    }
    if(shown.roads)
    {
        const float width = std::clamp(pxPerNode * ROAD_WIDTH_PER_NODE, 1.f, MAX_ROAD_WIDTH);
        const Rgba color = uiTokens::withAlpha(ROAD, getRoadOpacity(pxPerNode));
        // (the dark edge comes with the one of the buildings)
        const Rgba halo = uiTokens::withAlpha(HALO, getBuildingMark(pxPerNode).rimOpacity);
        for(const Piece& road : roads_)
        {
            const PointF from = toScreen(road.from), to = toScreen(road.to);
            if(halo.a > 0)
                halos.push_back({from, to, (width + 1.f) * pixel, halo});
            lines.push_back({from, to, width * pixel, color});
        }
    }
    if(shown.houses)
    {
        const BuildingMark mark = getBuildingMark(pxPerNode);
        const Rgba rim = uiTokens::withAlpha(HALO, mark.rimOpacity);
        for(const PointF& building : buildings_)
        {
            const PointF pos = toScreen(building);
            if(mark.rimOpacity > 0.f)
                halos.push_back({pos, pos, (mark.size + 2.f) * pixel, rim});
            lines.push_back({pos, pos, mark.size * pixel, BUILDING});
        }
    }
    const uiPainter::ScissorScope scissor(rect);
    uiPainter::lines(halos);
    uiPainter::lines(lines);
}

bool OverviewMap::isResizing(const Extent& size)
{
    const unsigned now = VIDEODRIVER.getTickCount();
    if(size != drawnSize_)
    {
        if(drawnSize_ != Extent(0, 0))
            lastResizeTime_ = now;
        drawnSize_ = size;
    }
    return lastResizeTime_ != 0 && now - lastResizeTime_ < RESIZE_REST_MS;
}

bool OverviewMap::draw(const GameWorldViewer& viewer, const Rect& rect, const Shown& shown)
{
    if(picture_.hasFailed())
        return false;
    // Frames of the capture mode have to show the world as it is
    const bool isReproducible = devConfig::isReproducible();
    bool isSnapshotNew = true;
    if(isReproducible)
        snapshot_.readAll(viewer);
    else
        isSnapshotNew = snapshot_.readRows(viewer, mapSize_.y / DRAWS_PER_SNAPSHOT + 1u);
    if(isSnapshotNew)
        updateMarks();

    const uiPainter::RectF target = uiPainter::toRectF(rect);
    const float pxPerNode = target.getWidth() * uiPainter::getScale() / static_cast<float>(mapSize_.x);
    float landStrength = 0.f;
    if(shown.territory)
        landStrength = pxPerNode < SMALL_PX_PER_NODE ? LAND_STRENGTH_SMALL : LAND_STRENGTH;

    picture_.update(isReproducible);
    const bool isSizeAtRest = !isResizing(rect.getSize()) || isReproducible;
    if(!picture_.isPainting() && isSizeAtRest)
    {
        const bool isLandNew = landStrength != picture_.getLandStrength();
        const bool isDue = isReproducible || VIDEODRIVER.getTickCount() - lastPaintTime_ >= PAINT_INTERVAL_MS;
        if(isLandNew || (isSnapshotNew && isDue && snapshot_.getNodes() != picture_.getNodes()))
        {
            lastPaintTime_ = VIDEODRIVER.getTickCount();
            picture_.startPainting(snapshot_.getNodes(), landStrength);
            if(isReproducible)
                picture_.update(true);
        }
    }
    if(picture_.hasFailed())
        return false;
    if(!picture_.getTexture())
    {
        drawPlaceOfPicture(target);
        return true;
    }
    uiPainter::texturedRect(target, uiPainter::RectF(0.f, 0.f, 1.f, 1.f), picture_.getTexture(),
                            Rgba(0xff, 0xff, 0xff, 0xff));
    drawMarks(target, shown, pxPerNode);
    return true;
}

void prepare(std::shared_ptr<OverviewMap>& map, const GameWorldViewer& viewer)
{
    if(!isShown())
        map.reset();
    else if(!map || !map->isFor(viewer))
    {
        // (the old one ends first, two pictures are never in memory)
        map.reset();
        releaseFilePictures();
        map = std::make_shared<OverviewMap>(viewer);
    }
}

bool draw(std::shared_ptr<OverviewMap>& map, const GameWorldViewer& viewer, const Rect& rect, const Shown& shown)
{
    prepare(map, viewer);
    return map && map->draw(viewer, rect, shown);
}

} // namespace graphicsMod::overview
