// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiMarks.h"
#include "UiPainter.h"
#include <algorithm>

namespace graphicsMod::uiMarks {

namespace {
    /// Line width of the angle in lines of the theme
    constexpr float ANGLE_LINE = 1.5f;
    /// Gap between the squares as a part of the width of the mark
    constexpr float SQUARE_GAP = 0.25f;
    /// Rounding of the corners of a square at most as a part of its side, small squares stay square
    constexpr float SQUARE_ROUNDING = 0.2f;
} // namespace

void drawAngle(const float x, const float y, const float size, const uiTokens::Rgba color, const bool pointsUp)
{
    const float rise = pointsUp ? -size / 4.f : size / 4.f;
    uiPainter::line(x - size / 2.f, y - rise, x, y + rise, ANGLE_LINE * uiTokens::LINE_WIDTH, color);
    uiPainter::line(x, y + rise, x + size / 2.f, y - rise, ANGLE_LINE * uiTokens::LINE_WIDTH, color);
}

void drawSquares(const float x, const float y, const float size, const uiTokens::Rgba color, const float scale)
{
    const float gap = SQUARE_GAP * size;
    const float cell = (size - gap) / 2.f;
    for(int row = 0; row < 2; ++row)
    {
        for(int col = 0; col < 2; ++col)
        {
            const float left = x - size / 2.f + static_cast<float>(col) * (cell + gap);
            const float top = y - size / 2.f + static_cast<float>(row) * (cell + gap);
            uiPainter::fillRoundRect(uiPainter::RectF(left, top, left + cell, top + cell),
                                     std::min(uiTokens::RADIUS_SMALL * scale, SQUARE_ROUNDING * cell), color);
        }
    }
}

} // namespace graphicsMod::uiMarks
