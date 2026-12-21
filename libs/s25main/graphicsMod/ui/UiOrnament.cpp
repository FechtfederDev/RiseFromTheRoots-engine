// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiOrnament.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace graphicsMod::uiOrnament {

namespace {
    using uiPainter::RectF;

    /// The meander of the Roman plan: one cell of the pattern as a path in a cell of 24 x 12, the strokes 1.5 wide
    struct PathPoint
    {
        constexpr PathPoint(int px, int py) : x(px), y(py) {}
        int x, y;
    };
    constexpr std::array<PathPoint, 8> MEANDER_PATH = {PathPoint(0, 11), PathPoint(22, 11), PathPoint(22, 1),
                                                       PathPoint(6, 1),  PathPoint(6, 8),   PathPoint(16, 8),
                                                       PathPoint(16, 4), PathPoint(10, 4)};
    constexpr float MEANDER_CELL_WIDTH = 24.f;
    /// The path spans these rows of the cell
    constexpr float MEANDER_TOP = 1.f;
    constexpr float MEANDER_BOTTOM = 11.f;
    constexpr float MEANDER_STROKE = 1.5f;
    /// A cell is this many times as wide as high
    constexpr float MEANDER_ASPECT = 2.f;
} // namespace

std::vector<RectF> getMeanderStrokes(const RectF& bandPixels)
{
    std::vector<RectF> strokes;
    const float height = std::round(bandPixels.getHeight());
    const float cellWidth = std::round(height * MEANDER_ASPECT);
    const float bandWidth = std::round(bandPixels.getWidth());
    if(height < 1.f || cellWidth < 1.f || bandWidth < cellWidth)
        return strokes;
    const float stroke = std::max(1.f, std::round(MEANDER_STROKE * height / (MEANDER_BOTTOM + 1.f)));
    // Each point of the path becomes the left or top edge of a stroke, so the strokes stay inside the cell
    const auto toX = [cellWidth](int x) { return std::round(static_cast<float>(x) / MEANDER_CELL_WIDTH * cellWidth); };
    const auto toY = [height, stroke](int y) {
        return std::round((static_cast<float>(y) - MEANDER_TOP) / (MEANDER_BOTTOM - MEANDER_TOP) * (height - stroke));
    };
    float pathRight = 0.f;
    for(const PathPoint& pt : MEANDER_PATH)
        pathRight = std::max(pathRight, toX(pt.x) + stroke);
    const auto numCells = static_cast<unsigned>((bandWidth - pathRight) / cellWidth) + 1;
    // Centred in the band
    const float usedWidth = (static_cast<float>(numCells - 1) * cellWidth) + pathRight;
    const float left = std::round(bandPixels.left) + std::floor((bandWidth - usedWidth) / 2.f);
    const float top = std::round(bandPixels.top);
    strokes.reserve(numCells * (MEANDER_PATH.size() - 1));
    for(unsigned cell = 0; cell < numCells; ++cell)
    {
        const float cellLeft = left + (static_cast<float>(cell) * cellWidth);
        for(unsigned i = 1; i < MEANDER_PATH.size(); ++i)
        {
            const float x0 = cellLeft + toX(MEANDER_PATH[i - 1].x);
            const float x1 = cellLeft + toX(MEANDER_PATH[i].x);
            const float y0 = top + toY(MEANDER_PATH[i - 1].y);
            const float y1 = top + toY(MEANDER_PATH[i].y);
            // The corners belong to the horizontal strokes: no pixel is covered twice (faint colours stay even)
            if(x0 == x1)
                strokes.emplace_back(x0, std::min(y0, y1) + stroke, x0 + stroke, std::max(y0, y1));
            else
                strokes.emplace_back(std::min(x0, x1), y0, std::max(x0, x1) + stroke, y0 + stroke);
        }
    }
    return strokes;
}

void meander(const RectF& band, uiTokens::Rgba color)
{
    const float scale = uiPainter::getScale();
    const RectF bandPixels(band.left * scale, band.top * scale, band.right * scale, band.bottom * scale);
    for(const RectF& stroke : getMeanderStrokes(bandPixels))
    {
        uiPainter::fillRect(RectF(stroke.left / scale, stroke.top / scale, stroke.right / scale, stroke.bottom / scale),
                            color);
    }
}

} // namespace graphicsMod::uiOrnament
