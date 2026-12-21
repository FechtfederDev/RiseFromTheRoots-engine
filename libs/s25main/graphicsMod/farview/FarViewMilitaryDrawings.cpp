// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewMilitaryDrawings.h"
#include "RTTR_Assert.h"
#include "graphicsMod/core/MathHelpers.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace graphicsMod::farView::militaryDrawings {

namespace {
    namespace tok = uiTokens;
    using uiPainter::RectF;
    using uiPainter::Segment;

    /// Lines thinner than this vanish at small scales, in units of the interface
    constexpr float MIN_LINE_WIDTH = 1.f;
    /// A free place: its outline and its spear fainter than a soldier
    constexpr float FREE_OUTLINE_ALPHA = 0.45f;
    constexpr float FREE_SPEAR_ALPHA = 0.3f;
    /// The blade light, so the sword reads even small, and the spark pale gold
    constexpr tok::Rgba BLADE(0xdd, 0xd6, 0xc6, 0xff);
    constexpr tok::Rgba SPARK(0xf0, 0xd9, 0xa0, 0xff);
    /// The bands of the zones not lit
    constexpr float UNLIT_BAND_ALPHA = 0.25f;
    constexpr float SYMBOL_EDGE_ALPHA = 0.5f;
    /// The rail of a slider beside its lit part
    constexpr float RAIL_ALPHA = 0.45f;
    constexpr float RAIL_WIDTH = 2.f;
    constexpr float LIT_RAIL_WIDTH = 3.f;
    constexpr float HANDLE_RADIUS = 2.f;

    float width(const float w) { return std::max(w, MIN_LINE_WIDTH); }

    void fillCircle(const PointF& centre, const float radius, const tok::Rgba color)
    {
        uiPainter::fillRoundRect(RectF(centre.x - radius, centre.y - radius, centre.x + radius, centre.y + radius),
                                 radius, color);
    }

    void fillPolygon(const std::array<PointF, 4>& corners, const tok::Rgba color)
    {
        uiPainter::fillGradientQuad(corners, {color, color, color, color});
    }

    /// Lines through the points, each segment its own straight line
    void addPolyline(std::vector<Segment>& segments, const std::vector<PointF>& points, const float lineWidth,
                     const tok::Rgba color)
    {
        for(size_t i = 1; i < points.size(); i++)
            segments.push_back(Segment{points[i - 1], points[i], width(lineWidth), color});
    }
} // namespace

void drawSoldier(const PointF& foot, const float scale, const tok::Rgba color, const bool isPresent)
{
    const auto at = [&](const float dx, const float dy) { return PointF(foot.x + dx * scale, foot.y + dy * scale); };
    const PointF head = at(0.f, -25.f);
    const float headRadius = 4.2f * scale;
    const std::array<PointF, 4> body = {at(-5.f, -19.f), at(5.f, -19.f), at(6.5f, 0.f), at(-6.5f, 0.f)};
    std::vector<Segment> segments;
    if(isPresent)
    {
        fillCircle(head, headRadius, color);
        fillPolygon(body, color);
        addPolyline(segments, {at(9.f, -31.f), at(9.f, 0.f)}, 1.6f * scale, color);
    } else
    {
        const tok::Rgba outline = tok::withAlpha(color, FREE_OUTLINE_ALPHA);
        const float outlineWidth = width(1.2f * scale);
        uiPainter::strokeRoundRect(
          RectF(head.x - headRadius, head.y - headRadius, head.x + headRadius, head.y + headRadius), headRadius,
          outlineWidth, outline);
        addPolyline(segments, {body[0], body[1], body[2], body[3], body[0]}, outlineWidth, outline);
        addPolyline(segments, {at(9.f, -31.f), at(9.f, 0.f)}, outlineWidth, tok::withAlpha(color, FREE_SPEAR_ALPHA));
    }
    uiPainter::lines(segments);
}

void drawFighter(const PointF& foot, const float scale, const tok::Rgba color, const bool facesRight)
{
    const float side = facesRight ? 1.f : -1.f;
    const auto at = [&](const float dx, const float dy) {
        return PointF(foot.x + side * dx * scale, foot.y + dy * scale);
    };
    std::vector<Segment> segments;
    addPolyline(segments, {at(1.f, -11.f), at(5.f, -5.f), at(9.f, 0.f)}, 3.2f * scale, color);
    addPolyline(segments, {at(-1.f, -11.f), at(-5.f, -6.f), at(-9.f, -1.f)}, 3.2f * scale, color);
    addPolyline(segments, {at(4.f, -20.f), at(11.f, -17.f)}, 2.6f * scale, color);
    addPolyline(segments, {at(11.f, -17.f), at(27.f, -24.f)}, 2.f * scale, BLADE);
    addPolyline(segments, {at(10.f, -21.f), at(13.f, -13.5f)}, 2.2f * scale, color);
    uiPainter::lines(segments);
    fillPolygon({at(-2.f, -21.f), at(6.f, -22.f), at(4.f, -10.f), at(-4.f, -11.f)}, color);
    fillCircle(at(5.f, -26.5f), 4.2f * scale, color);
}

void drawSpark(const PointF& centre, const float radius)
{
    constexpr unsigned NUM_RAYS = 8;
    // Every second ray shorter, all starting a little off the centre
    constexpr float INNER = 0.35f;
    constexpr float SHORT_RAY = 0.65f;
    std::vector<Segment> segments;
    for(unsigned i = 0; i < NUM_RAYS; i++)
    {
        const float angle = static_cast<float>(i) * 2.f * math::PI / NUM_RAYS;
        const float outer = radius * (i % 2 == 0 ? 1.f : SHORT_RAY);
        const PointF dir(std::cos(angle), std::sin(angle));
        segments.push_back(Segment{centre + dir * (radius * INNER), centre + dir * outer, width(1.6f), SPARK});
    }
    uiPainter::lines(segments);
}

void drawGate(const PointF& foot, const float scale, const tok::Rgba color)
{
    const auto box = [&](const float left, const float top, const float right, const float bottom) {
        uiPainter::fillRect(
          RectF(foot.x + left * scale, foot.y + top * scale, foot.x + right * scale, foot.y + bottom * scale), color);
    };
    // The wall beside the gate, over it and the three battlements
    box(-10.f, -26.f, -4.f, 0.f);
    box(4.f, -26.f, 10.f, 0.f);
    box(-4.f, -26.f, 4.f, -13.f);
    for(int i = 0; i < 3; i++)
        box(-10.f + 7.f * static_cast<float>(i), -30.f, -6.f + 7.f * static_cast<float>(i), -25.f);
}

void drawZoneSymbol(const RectF& box, const Zone zone)
{
    uiPainter::fillRoundRect(box, tok::RADIUS, tok::GROUND);
    uiPainter::strokeRoundRect(box, tok::RADIUS, tok::LINE_WIDTH, tok::withAlpha(BRONZE, SYMBOL_EDGE_ALPHA));
    // The symbol is drawn for a box of 40 x 34 and scaled to the box
    constexpr float SYMBOL_WIDTH = 40.f;
    constexpr float SYMBOL_HEIGHT = 34.f;
    const float sx = box.getWidth() / SYMBOL_WIDTH, sy = box.getHeight() / SYMBOL_HEIGHT;
    const auto at = [&](const float x, const float y) { return PointF(box.left + x * sx, box.top + y * sy); };
    constexpr unsigned WAVE_STEPS = 12;
    std::vector<PointF> wave;
    for(unsigned i = 0; i <= WAVE_STEPS; i++)
    {
        const float t = static_cast<float>(i) / WAVE_STEPS;
        wave.push_back(at(3.f + 34.f * t, 6.f - 2.f * std::sin(t * 2.f * math::PI)));
    }
    std::vector<Segment> segments;
    addPolyline(segments, wave, 2.f * sy, ENEMY);
    uiPainter::lines(segments);
    for(const Zone band : {Zone::Border, Zone::Centre, Zone::Interior})
    {
        const auto index = static_cast<float>(static_cast<int>(band));
        const PointF topLeft = at(5.f, 12.f + 7.f * index);
        const PointF bottomRight = at(35.f, 17.f + 7.f * index);
        const tok::Rgba color = band == zone ? BRONZE_LIGHT : tok::withAlpha(BRONZE, UNLIT_BAND_ALPHA);
        uiPainter::fillRoundRect(RectF(topLeft.x, topLeft.y, bottomRight.x, bottomRight.y), 1.f, color);
    }
}

float getHandleX(const RectF& track, const unsigned value, const unsigned scale)
{
    RTTR_Assert(scale > 0);
    const float left = track.left + HANDLE_WIDTH / 2.f;
    const float right = track.right - HANDLE_WIDTH / 2.f;
    return left + (right - left) * static_cast<float>(std::min(value, scale)) / static_cast<float>(scale);
}

void drawSlider(const RectF& track, const unsigned value, const unsigned scale)
{
    const float y = (track.top + track.bottom) / 2.f;
    const float handleX = getHandleX(track, value, scale);
    uiPainter::line(track.left, y, track.right, y, RAIL_WIDTH, tok::withAlpha(BRONZE, RAIL_ALPHA));
    uiPainter::line(track.left, y, handleX, y, LIT_RAIL_WIDTH, BRONZE_LIGHT);
    const RectF handle(handleX - HANDLE_WIDTH / 2.f, track.top, handleX + HANDLE_WIDTH / 2.f, track.bottom);
    uiPainter::fillRoundRect(handle, HANDLE_RADIUS, BRONZE_LIGHT);
    uiPainter::strokeRoundRect(handle, HANDLE_RADIUS, tok::LINE_WIDTH, tok::GROUND);
}

void drawChartSymbol(const RectF& box, const tok::Rgba color)
{
    // Three bars side by side, a third of the box wide each with gaps, of rising heights
    constexpr std::array<float, 3> HEIGHTS = {0.5f, 0.75f, 1.f};
    const float barWidth = box.getWidth() / 4.f;
    const float gap = barWidth / 2.f;
    for(size_t i = 0; i < HEIGHTS.size(); i++)
    {
        const float left = box.left + static_cast<float>(i) * (barWidth + gap);
        uiPainter::fillRect(RectF(left, box.bottom - box.getHeight() * HEIGHTS[i], left + barWidth, box.bottom), color);
    }
}

} // namespace graphicsMod::farView::militaryDrawings
