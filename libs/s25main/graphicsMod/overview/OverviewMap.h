// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Rect.h"
#include "graphicsMod/course/CourseLand.h"
#include "graphicsMod/overview/OverviewPainter.h"
#include "graphicsMod/overview/OverviewPicture.h"
#include "graphicsMod/overview/OverviewSnapshot.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTokens.h"
#include <memory>
#include <string>
#include <vector>

class GameWorldViewer;

/// The outline map of a running game as a detailed picture (OverviewPainter) instead of two pixels per node: setting
/// ui_minimap_picture. The picture is painted in the background from what the player knows; until the first one is
/// ready its place is a quiet area. Borders, roads and buildings are drawn over it in the resolution of the window.
/// Display only.
namespace graphicsMod::overview {

/// How a building is drawn where a node of the map has so many pixels of the screen: size in pixels, opacity of its
/// dark rim (0: none)
struct BuildingMark
{
    float size, rimOpacity;
};
BuildingMark getBuildingMark(float pxPerNode);
/// Roads are faint until the buildings have their rim, so that these stand out
float getRoadOpacity(float pxPerNode);
/// Light between two players, else the lightened colour of the owner so that it stands out of its land
uiTokens::Rgba getBorderColor(const gameCourse::BorderPiece& piece, const std::vector<uiTokens::Rgba>& playerColors);

/// What the buttons of the window of the outline map show
struct Shown
{
    bool territory = true, houses = true, roads = true;
};

class OverviewMap
{
public:
    explicit OverviewMap(const GameWorldViewer& viewer);
    OverviewMap(const OverviewMap&) = delete;
    OverviewMap& operator=(const OverviewMap&) = delete;

    /// True if the picture is one of this view: another player, all of the map shown or hidden, or other ground
    /// textures need a new one, so nothing of the old one is ever seen
    bool isFor(const GameWorldViewer& viewer) const;
    /// Follows the world and draws the map into the rectangle, or a quiet area while there is no picture yet. False if
    /// there will be none: nothing is drawn then
    bool draw(const GameWorldViewer& viewer, const Rect& rect, const Shown& shown);

private:
    /// What tells one view from another
    struct View
    {
        unsigned player = 0;
        bool isAllVisible = false;
        std::string groundDir;
        bool operator==(const View& o) const
        {
            return player == o.player && isAllVisible == o.isAllVisible && groundDir == o.groundDir;
        }
    };
    static View getView(const GameWorldViewer& viewer);

    void updateMarks();
    /// The window is being drawn larger or smaller
    bool isResizing(const Extent& size);
    void drawMarks(const uiPainter::RectF& rect, const Shown& shown, float pxPerNode) const;

    const View view_;
    const MapExtent mapSize_;
    Snapshot snapshot_;
    Picture picture_;
    unsigned lastPaintTime_;
    /// Size the map was drawn in last and when it changed, 0 for not since the first time
    Extent drawnSize_ = Extent(0, 0);
    unsigned lastResizeTime_ = 0;

    /// The owners and marks the lines below are of
    std::vector<uint8_t> land_, marks_;
    std::vector<gameCourse::BorderPiece> borders_;
    struct Piece
    {
        PointF from, to;
    };
    std::vector<Piece> roads_;
    std::vector<PointF> buildings_;
    std::vector<uiTokens::Rgba> playerColors_;
};

/// Draws the map into the rectangle over the original one, false if that one stays
bool draw(std::shared_ptr<OverviewMap>& map, const GameWorldViewer& viewer, const Rect& rect, const Shown& shown);

} // namespace graphicsMod::overview
