// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "Point.h"
#include "Rect.h"
#include "UiTokens.h"
#include <array>
#include <cstdint>
#include <vector>

/// Shapes of the interface theme drawn with the fixed function of GL in units of the interface. Edges are put on whole
/// screen pixels and hairlines are one screen pixel wide, so the shapes stay sharp at every GUI scale.
namespace graphicsMod::uiPainter {

struct RectF
{
    constexpr RectF(float leftX, float topY, float rightX, float bottomY) noexcept
        : left(leftX), top(topY), right(rightX), bottom(bottomY)
    {}
    float left, top, right, bottom;

    constexpr float getWidth() const { return right - left; }
    constexpr float getHeight() const { return bottom - top; }
    /// The rectangle grown by d on every side (shrunk for d < 0)
    constexpr RectF grown(float d) const { return RectF(left - d, top - d, right + d, bottom + d); }
};

/// The rectangle of RttR in units of the interface
RectF toRectF(const Rect& rect);

/// Screen pixels per unit of the interface (window size over render size)
float getScale();
/// The coordinate on the nearest screen pixel
float snap(float value, float scale);
/// The rectangle with its edges on screen pixels
RectF snap(const RectF& rect, float scale);

void fillRect(const RectF& rect, uiTokens::Rgba color);
void fillRoundRect(const RectF& rect, float radius, uiTokens::Rgba color);
/// Line of the given width inside the edge of the rounded rectangle
void strokeRoundRect(const RectF& rect, float radius, float width, uiTokens::Rgba color);
/// fillRoundRect with soft edges of one screen pixel
void fillSoftRoundRect(const RectF& rect, float radius, uiTokens::Rgba color, float scale);
/// strokeRoundRect with soft edges of one screen pixel
void strokeSoftRoundRect(const RectF& rect, float radius, float width, uiTokens::Rgba color, float scale);
/// Soft shadow under the rounded rectangle, moved down by offsetY and spread by blur
void dropShadow(const RectF& rect, float radius, float offsetY, float blur, uiTokens::Rgba color);
/// Lines of one screen pixel at the multiples of step inside the rectangle (grid of the plan)
void grid(const RectF& rect, float step, uiTokens::Rgba color, float scale);
/// Straight line from (x0, y0) to (x1, y1) of the given width (symbols of the window buttons)
void line(float x0, float y0, float x1, float y1, float width, uiTokens::Rgba color);
/// A straight line of lines(); a point (a == b) is a square as wide as the line
struct Segment
{
    PointF a, b;
    float width;
    uiTokens::Rgba color;
};
/// Many straight lines at once (drawings of many lines as the chronicle of the title page)
void lines(const std::vector<Segment>& segments);
/// The part texCoords (0..1) of the texture drawn into the rectangle, modulated by the colour (pictures in buttons)
void texturedRect(const RectF& rect, const RectF& texCoords, unsigned texture, uiTokens::Rgba color);
/// Any quadrilateral of the texture: the points of texCoords (0..1) drawn to the corners in the same order
void texturedQuad(const std::array<PointF, 4>& corners, const std::array<PointF, 4>& texCoords, unsigned texture,
                  uiTokens::Rgba color);
/// A corner of a textured strip: its place on the desktop, its texture coordinate and its colour
struct StripVertex
{
    PointF pos;
    PointF texCoord;
    uiTokens::Rgba color;
};
/// Triangle strip with the texture, each corner in its colour (drawn in both windings)
void texturedStrip(const std::vector<StripVertex>& vertices, unsigned texture);

/// For each point of a polyline the offset from the line to its left edge (seen along the line): half the width long
/// across a straight part, mitred at a bend, at most a few times half the width at sharp bends. A point at the place
/// of its predecessor takes the offset of the segment before.
std::vector<PointF> getPolylineOffsets(const std::vector<DrawPoint>& points, float halfWidth);
/// Polyline of the given width through the points with soft edges of one screen pixel (curves of the statistics)
void polyline(const std::vector<DrawPoint>& points, float width, uiTokens::Rgba color, float scale);

/// Line through the points with a width per point and soft edges of one screen pixel (threads that taper to their
/// ends); thinner than a screen pixel the line fades instead
void taperedLine(const std::vector<PointF>& points, const std::vector<float>& widths, uiTokens::Rgba color,
                 float scale);
/// Round light from the colour in the centre to nothing at the radius
void glow(const PointF& centre, float radius, uiTokens::Rgba color);

/// Shapes collected to be drawn in one call of GL instead of vertex by vertex: many threads or roads of a view cost
/// one draw. The triangles are those the shapes draw alone, in the same order, so the image is the same.
class Batch
{
public:
    /// taperedLine into the batch
    void taperedLine(const std::vector<PointF>& points, const std::vector<float>& widths, uiTokens::Rgba color,
                     float scale);
    /// glow into the batch
    void glow(const PointF& centre, float radius, uiTokens::Rgba color);
    /// Triangle with a colour per corner
    void addTriangle(const std::array<PointF, 3>& corners, const std::array<uiTokens::Rgba, 3>& colors);
    /// Draws the triangles collected with the state of GL set (blending, matrices) and forgets them
    void draw();

private:
    void addVertex(const PointF& pos, uiTokens::Rgba color);

    std::vector<float> positions_;
    std::vector<uint8_t> colors_;
};
/// Quadrilateral with a colour per corner, blended between them (beams of light)
void fillGradientQuad(const std::array<PointF, 4>& corners, const std::array<uiTokens::Rgba, 4>& colors);

/// Draws only into the rectangle (units of the desktop) while it lives, then into the box before again
class ScissorScope
{
public:
    explicit ScissorScope(const RectF& rect);
    ~ScissorScope();
    ScissorScope(const ScissorScope&) = delete;
    ScissorScope& operator=(const ScissorScope&) = delete;

private:
    std::array<int, 4> old_{};
};
} // namespace graphicsMod::uiPainter
