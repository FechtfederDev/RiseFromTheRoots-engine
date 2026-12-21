// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiCharts.h"
#include "Loader.h"
#include "UiTheme.h"
#include "ogl/FontStyle.h"
#include "ogl/glFont.h"
#include <algorithm>
#include <cmath>

namespace graphicsMod::uiCharts {

namespace {
    namespace tok = uiTokens;
    using uiPainter::RectF;

    /// Index of the paper scroll under the charts of the statistics in the archive "io"
    constexpr unsigned CHART_PAPER_INDEX = 228;
    /// Luma (Rec. 709 weights of the sRGB values) from which a colour counts as light ground: the middle of the
    /// range, slightly lowered so that saturated light colours (yellow, purple of the players) count as light
    constexpr float LIGHT_LUMA = 0.45f;
    constexpr float LUMA_RED = 0.2126f;
    constexpr float LUMA_GREEN = 0.7152f;
    constexpr float LUMA_BLUE = 0.0722f;
} // namespace

bool isChartPaper(const ITexture& picture)
{
    return &picture == LOADER.getImageN("io", CHART_PAPER_INDEX);
}

void drawSheet(const RectF& rect, float scale)
{
    const RectF r = uiPainter::snap(rect, scale);
    uiPainter::fillRoundRect(r, tok::RADIUS, tok::CHART_SHEET);
    uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, tok::LINE);
}

bool isLight(unsigned color)
{
    const tok::Rgba c = tok::fromArgb(color);
    const float luma = ((LUMA_RED * c.r) + (LUMA_GREEN * c.g) + (LUMA_BLUE * c.b)) / 255.f;
    return luma >= LIGHT_LUMA;
}

} // namespace graphicsMod::uiCharts

/// The parts of the theme in the windows of the statistics: axes and curves of the charts, boxes of the players
namespace graphicsMod::uiTheme {

namespace {
    namespace tok = uiTokens;
    using uiPainter::RectF;

    /// The time axis lies this far below the area, so curves at the minimum stay visible (as in the original)
    constexpr int TIME_AXIS_GAP = 2;
    /// Marks on the axes: the value marks reach out of the area, the time marks below the time axis
    constexpr int VALUE_MARK_LENGTH = 4;
    constexpr int TIME_MARK_LENGTH = 2;
    /// Text of a box of a player: one unit below the centre like the original
    constexpr int PLAYER_TEXT_OFFSET_Y = 1;

    /// Width in units of a line that is the given width on whole screen pixels, at least one pixel
    float getLineWidth(float widthUnits, float scale) { return std::max(1.f, std::round(widthUnits * scale)) / scale; }
    void horizontalLine(float left, float right, float y, float width, tok::Rgba color, float scale)
    {
        const float top = uiPainter::snap(y, scale);
        uiPainter::fillRect(RectF(uiPainter::snap(left, scale), top, uiPainter::snap(right, scale), top + width),
                            color);
    }
    void verticalLine(float x, float top, float bottom, float width, tok::Rgba color, float scale)
    {
        const float left = uiPainter::snap(x, scale);
        uiPainter::fillRect(RectF(left, uiPainter::snap(top, scale), left + width, uiPainter::snap(bottom, scale)),
                            color);
    }
} // namespace

bool drawChartFrame(const ChartFrame& frame)
{
    if(!isActive())
        return false;
    const float scale = uiPainter::getScale();
    // The grid in hairlines of one screen pixel, the axes as wide as the lines of the controls
    const float gridWidth = 1.f / scale;
    const float axisWidth = getLineWidth(tok::LINE_WIDTH, scale);
    const auto left = static_cast<float>(frame.area.left);
    const auto right = static_cast<float>(frame.area.right);
    const auto top = static_cast<float>(frame.area.top);
    // The middle mark of the values as the original: half the height, rounded down
    const auto middle = static_cast<float>(frame.area.top + static_cast<int>(frame.area.getSize().y / 2));
    const auto timeAxis = static_cast<float>(frame.area.bottom + TIME_AXIS_GAP);

    // Grid: the marked values (maximum and half of it) and the marked times
    for(const float y : {top, middle})
        horizontalLine(left, right, y, gridWidth, tok::CHART_GRID, scale);
    for(const int markX : frame.timeMarksX)
    {
        if(markX < frame.area.right)
            verticalLine(static_cast<float>(markX), top, timeAxis, gridWidth, tok::CHART_GRID, scale);
    }
    // Axes and their marks
    horizontalLine(left, right + axisWidth, timeAxis, axisWidth, tok::CHART_AXIS, scale);
    verticalLine(right, top, timeAxis, axisWidth, tok::CHART_AXIS, scale);
    for(const float y : {top, middle})
        horizontalLine(right, right + VALUE_MARK_LENGTH, y, axisWidth, tok::CHART_AXIS, scale);
    for(const int markX : frame.timeMarksX)
        verticalLine(static_cast<float>(markX), timeAxis, timeAxis + TIME_MARK_LENGTH, axisWidth, tok::CHART_AXIS,
                     scale);
    return true;
}

bool drawChartCurve(const std::vector<DrawPoint>& points, unsigned color)
{
    if(!isActive())
        return false;
    const float scale = uiPainter::getScale();
    const tok::Rgba halo = uiCharts::isLight(color) ? tok::CHART_HALO_DARK : tok::CHART_HALO_LIGHT;
    uiPainter::polyline(points, tok::CHART_CURVE_WIDTH + (2.f * tok::CHART_HALO_WIDTH), halo, scale);
    uiPainter::polyline(points, tok::CHART_CURVE_WIDTH, tok::fromArgb(color), scale);
    return true;
}

bool drawPlayerBox(const glFont& font, const Rect& rect, unsigned playerColor, const std::string& text)
{
    if(!isActive())
        return false;
    uiPainter::fillRect(uiPainter::snap(uiPainter::toRectF(rect), uiPainter::getScale()), tok::fromArgb(playerColor));
    const DrawPoint center = rect.getOrigin() + DrawPoint(rect.getSize() / 2u) + DrawPoint(0, PLAYER_TEXT_OFFSET_Y);
    font.draw(center, text, FontStyle::CENTER | FontStyle::VCENTER | FontStyle::NO_OUTLINE,
              getTextColorOn(playerColor));
    return true;
}

unsigned getTextColorOn(unsigned ground)
{
    return tok::toArgb(uiCharts::isLight(ground) ? tok::INK : tok::TEXT);
}

} // namespace graphicsMod::uiTheme
