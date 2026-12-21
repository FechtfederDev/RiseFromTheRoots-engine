// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiPainter.h"
#include "RTTR_Assert.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/core/MathHelpers.h"
#include <glad/glad.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace graphicsMod::uiPainter {

namespace {
    /// Segments of a quarter circle: the radii are a few pixels, more would not be seen
    constexpr unsigned CORNER_SEGMENTS = 4;
    constexpr unsigned NUM_OUTLINE_POINTS = 4 * (CORNER_SEGMENTS + 1);
    /// Layers of a shadow: each spreads it a bit further with a part of its opacity
    constexpr unsigned SHADOW_LAYERS = 6;
    /// Longest mitre of a polyline in parts of half its width: sharper bends are cut there (as miterlimit 4 of SVG)
    constexpr float MITER_LIMIT = 4.f;
    /// Shorter sums of two normals count as none: the segments before and after a point run back on each other
    constexpr float MIN_NORMAL_LENGTH = 1e-3f;
    /// Segments of a full circle: round enough for soft lights up to a few dozen pixels
    constexpr unsigned CIRCLE_SEGMENTS = 32;

    struct Point
    {
        constexpr Point() : x(0.f), y(0.f) {}
        constexpr Point(float px, float py) : x(px), y(py) {}
        float x, y;
    };
    using Outline = std::array<Point, NUM_OUTLINE_POINTS>;

    Point getCentre(const RectF& rect) { return Point((rect.left + rect.right) / 2.f, (rect.top + rect.bottom) / 2.f); }

    /// Points around the rounded rectangle, clockwise from the top left corner
    Outline getOutline(const RectF& rect, float radius)
    {
        const float r = std::max(0.f, std::min({radius, rect.getWidth() / 2.f, rect.getHeight() / 2.f}));
        // Centres of the corner arcs and the angle each arc starts at (top left, top right, bottom right, left)
        const std::array<Point, 4> centres = {Point(rect.left + r, rect.top + r), Point(rect.right - r, rect.top + r),
                                              Point(rect.right - r, rect.bottom - r),
                                              Point(rect.left + r, rect.bottom - r)};
        Outline out{};
        unsigned i = 0;
        for(unsigned corner = 0; corner < 4; ++corner)
        {
            const float start = math::PI + (static_cast<float>(corner) * math::PI / 2.f);
            for(unsigned s = 0; s <= CORNER_SEGMENTS; ++s)
            {
                const float angle = start + (static_cast<float>(s) * (math::PI / 2.f) / CORNER_SEGMENTS);
                out[i++] = Point(centres[corner].x + (r * std::cos(angle)), centres[corner].y + (r * std::sin(angle)));
            }
        }
        return out;
    }

    void setColor(uiTokens::Rgba color) { glColor4ub(color.r, color.g, color.b, color.a); }

    /// Untextured drawing: the fixed function of RttR draws with the texture and face culling on; the shapes are
    /// drawn in both windings (fans, strips, lines in any direction)
    class UntexturedScope
    {
    public:
        UntexturedScope() : isCulling_(glIsEnabled(GL_CULL_FACE) == GL_TRUE)
        {
            glDisable(GL_TEXTURE_2D);
            if(isCulling_)
                glDisable(GL_CULL_FACE);
        }
        ~UntexturedScope()
        {
            if(isCulling_)
                glEnable(GL_CULL_FACE);
            glEnable(GL_TEXTURE_2D);
        }
        UntexturedScope(const UntexturedScope&) = delete;
        UntexturedScope& operator=(const UntexturedScope&) = delete;

    private:
        bool isCulling_;
    };

    /// The outline of the rounded rectangle grown by d on every side
    Outline getGrownOutline(const RectF& rect, float radius, float d)
    {
        return getOutline(rect.grown(d), std::max(0.f, radius + d));
    }

    void fillOutline(const Outline& outline, const Point& centre, uiTokens::Rgba color)
    {
        setColor(color);
        glBegin(GL_TRIANGLE_FAN);
        glVertex2f(centre.x, centre.y);
        for(const Point& pt : outline)
            glVertex2f(pt.x, pt.y);
        glVertex2f(outline.front().x, outline.front().y);
        glEnd();
    }

    /// The ring between two outlines, blended from the colour of one to that of the other
    void fillRing(const Outline& outer, uiTokens::Rgba outerColor, const Outline& inner, uiTokens::Rgba innerColor)
    {
        glBegin(GL_TRIANGLE_STRIP);
        for(unsigned i = 0; i <= NUM_OUTLINE_POINTS; ++i)
        {
            const unsigned idx = i % NUM_OUTLINE_POINTS;
            setColor(outerColor);
            glVertex2f(outer[idx].x, outer[idx].y);
            setColor(innerColor);
            glVertex2f(inner[idx].x, inner[idx].y);
        }
        glEnd();
    }
} // namespace

RectF toRectF(const Rect& rect)
{
    return RectF(static_cast<float>(rect.left), static_cast<float>(rect.top), static_cast<float>(rect.right),
                 static_cast<float>(rect.bottom));
}

float getScale()
{
    const Extent renderSize = VIDEODRIVER.getRenderSize();
    if(renderSize.x == 0)
        return 1.f;
    return static_cast<float>(VIDEODRIVER.getWindowSize().width) / static_cast<float>(renderSize.x);
}

float snap(float value, float scale)
{
    return std::round(value * scale) / scale;
}

RectF snap(const RectF& rect, float scale)
{
    return RectF(snap(rect.left, scale), snap(rect.top, scale), snap(rect.right, scale), snap(rect.bottom, scale));
}

void fillRect(const RectF& rect, uiTokens::Rgba color)
{
    if(color.a == 0 || rect.getWidth() <= 0.f || rect.getHeight() <= 0.f)
        return;
    const UntexturedScope untextured;
    setColor(color);
    glBegin(GL_QUADS);
    glVertex2f(rect.left, rect.top);
    glVertex2f(rect.left, rect.bottom);
    glVertex2f(rect.right, rect.bottom);
    glVertex2f(rect.right, rect.top);
    glEnd();
}

void fillRoundRect(const RectF& rect, float radius, uiTokens::Rgba color)
{
    if(color.a == 0 || rect.getWidth() <= 0.f || rect.getHeight() <= 0.f)
        return;
    if(radius <= 0.f)
    {
        fillRect(rect, color);
        return;
    }
    const UntexturedScope untextured;
    fillOutline(getOutline(rect, radius), getCentre(rect), color);
}

void fillSoftRoundRect(const RectF& rect, float radius, uiTokens::Rgba color, float scale)
{
    const float halfPixel = 0.5f / scale;
    if(color.a == 0 || rect.getWidth() <= 2.f * halfPixel || rect.getHeight() <= 2.f * halfPixel)
        return;
    const Outline solid = getGrownOutline(rect, radius, -halfPixel);
    const UntexturedScope untextured;
    fillOutline(solid, getCentre(rect), color);
    fillRing(getGrownOutline(rect, radius, halfPixel), uiTokens::withAlpha(color, 0.f), solid, color);
}

void strokeRoundRect(const RectF& rect, float radius, float width, uiTokens::Rgba color)
{
    if(color.a == 0 || width <= 0.f || rect.getWidth() <= 2.f * width || rect.getHeight() <= 2.f * width)
        return;
    const UntexturedScope untextured;
    fillRing(getOutline(rect, radius), color, getGrownOutline(rect, radius, -width), color);
}

void strokeSoftRoundRect(const RectF& rect, float radius, float width, uiTokens::Rgba color, float scale)
{
    const float halfPixel = 0.5f / scale;
    width = std::max(width, 2.f * halfPixel);
    if(color.a == 0 || rect.getWidth() <= 2.f * width || rect.getHeight() <= 2.f * width)
        return;
    const uiTokens::Rgba clear = uiTokens::withAlpha(color, 0.f);
    const Outline solidOuter = getGrownOutline(rect, radius, -halfPixel);
    const Outline solidInner = getGrownOutline(rect, radius, halfPixel - width);
    const UntexturedScope untextured;
    fillRing(getGrownOutline(rect, radius, halfPixel), clear, solidOuter, color);
    fillRing(solidOuter, color, solidInner, color);
    fillRing(solidInner, color, getGrownOutline(rect, radius, -width - halfPixel), clear);
}

void dropShadow(const RectF& rect, float radius, float offsetY, float blur, uiTokens::Rgba color)
{
    const RectF moved(rect.left, rect.top + offsetY, rect.right, rect.bottom + offsetY);
    // The layers overlap in the middle (hidden under the rectangle) and fade outwards
    const uiTokens::Rgba layer = uiTokens::withAlpha(color, 1.f / SHADOW_LAYERS);
    for(unsigned i = 1; i <= SHADOW_LAYERS; ++i)
    {
        const float spread = (blur * static_cast<float>(i) / SHADOW_LAYERS) - (blur / 2.f);
        fillRoundRect(moved.grown(spread), radius + std::max(0.f, spread), layer);
    }
}

void grid(const RectF& rect, float step, uiTokens::Rgba color, float scale)
{
    if(step <= 0.f || color.a == 0)
        return;
    const float pixel = 1.f / scale;
    const UntexturedScope untextured;
    setColor(color);
    glBegin(GL_QUADS);
    // Lines at whole multiples of the step, counted with integers
    const auto firstX = static_cast<int>(std::ceil(rect.left / step));
    const auto firstY = static_cast<int>(std::ceil(rect.top / step));
    for(int ix = firstX; static_cast<float>(ix) * step < rect.right; ++ix)
    {
        const float sx = snap(static_cast<float>(ix) * step, scale);
        glVertex2f(sx, rect.top);
        glVertex2f(sx, rect.bottom);
        glVertex2f(sx + pixel, rect.bottom);
        glVertex2f(sx + pixel, rect.top);
    }
    for(int iy = firstY; static_cast<float>(iy) * step < rect.bottom; ++iy)
    {
        const float sy = snap(static_cast<float>(iy) * step, scale);
        glVertex2f(rect.left, sy);
        glVertex2f(rect.left, sy + pixel);
        glVertex2f(rect.right, sy + pixel);
        glVertex2f(rect.right, sy);
    }
    glEnd();
}

void line(float x0, float y0, float x1, float y1, float width, uiTokens::Rgba color)
{
    const float dx = x1 - x0, dy = y1 - y0;
    const float len = std::sqrt((dx * dx) + (dy * dy));
    if(len <= 0.f || color.a == 0)
        return;
    // Normal of the line, half the width long
    const float nx = -dy / len * width / 2.f;
    const float ny = dx / len * width / 2.f;
    const UntexturedScope untextured;
    setColor(color);
    glBegin(GL_QUADS);
    glVertex2f(x0 + nx, y0 + ny);
    glVertex2f(x0 - nx, y0 - ny);
    glVertex2f(x1 - nx, y1 - ny);
    glVertex2f(x1 + nx, y1 + ny);
    glEnd();
}

void lines(const std::vector<Segment>& segments)
{
    if(segments.empty())
        return;
    const UntexturedScope untextured;
    glBegin(GL_QUADS);
    for(const Segment& s : segments)
    {
        if(s.color.a == 0)
            continue;
        const float dx = s.b.x - s.a.x, dy = s.b.y - s.a.y;
        const float len = std::sqrt((dx * dx) + (dy * dy));
        const float half = s.width / 2.f;
        // Normal of the line and the line itself half the width long; a point grows into a square
        const float nx = len > 0.f ? -dy / len * half : 0.f, ny = len > 0.f ? dx / len * half : half;
        const float ex = len > 0.f ? 0.f : half;
        setColor(s.color);
        glVertex2f(s.a.x + nx - ex, s.a.y + ny);
        glVertex2f(s.a.x - nx - ex, s.a.y - ny);
        glVertex2f(s.b.x - nx + ex, s.b.y - ny);
        glVertex2f(s.b.x + nx + ex, s.b.y + ny);
    }
    glEnd();
}

void texturedRect(const RectF& rect, const RectF& texCoords, unsigned texture, uiTokens::Rgba color)
{
    if(rect.getWidth() <= 0.f || rect.getHeight() <= 0.f)
        return;
    texturedQuad({PointF(rect.left, rect.top), PointF(rect.left, rect.bottom), PointF(rect.right, rect.bottom),
                  PointF(rect.right, rect.top)},
                 {PointF(texCoords.left, texCoords.top), PointF(texCoords.left, texCoords.bottom),
                  PointF(texCoords.right, texCoords.bottom), PointF(texCoords.right, texCoords.top)},
                 texture, color);
}

void texturedQuad(const std::array<PointF, 4>& corners, const std::array<PointF, 4>& texCoords, unsigned texture,
                  uiTokens::Rgba color)
{
    if(!texture || color.a == 0)
        return;
    VIDEODRIVER.bindTexture(texture);
    const bool isCulling = glIsEnabled(GL_CULL_FACE) == GL_TRUE;
    if(isCulling)
        glDisable(GL_CULL_FACE);
    setColor(color);
    glBegin(GL_QUADS);
    for(unsigned i = 0; i < corners.size(); ++i)
    {
        glTexCoord2f(texCoords[i].x, texCoords[i].y);
        glVertex2f(corners[i].x, corners[i].y);
    }
    glEnd();
    if(isCulling)
        glEnable(GL_CULL_FACE);
}

void texturedStrip(const std::vector<StripVertex>& vertices, unsigned texture)
{
    if(!texture || vertices.size() < 3)
        return;
    VIDEODRIVER.bindTexture(texture);
    const bool isCulling = glIsEnabled(GL_CULL_FACE) == GL_TRUE;
    if(isCulling)
        glDisable(GL_CULL_FACE);
    glBegin(GL_TRIANGLE_STRIP);
    for(const StripVertex& v : vertices)
    {
        setColor(v.color);
        glTexCoord2f(v.texCoord.x, v.texCoord.y);
        glVertex2f(v.pos.x, v.pos.y);
    }
    glEnd();
    if(isCulling)
        glEnable(GL_CULL_FACE);
}

namespace {
    template<typename T_Point>
    std::vector<PointF> getOffsets(const std::vector<T_Point>& points, float halfWidth)
    {
        std::vector<PointF> offsets(points.size(), PointF(0.f, 0.f));
        if(points.size() < 2)
            return offsets;
        // Left normal of each segment; a segment without length takes the normal of the one before (after at the
        // start)
        std::vector<PointF> normals(points.size() - 1, PointF(0.f, 0.f));
        std::optional<size_t> firstWithLength;
        for(size_t i = 0; i < normals.size(); ++i)
        {
            const auto dx = static_cast<float>(points[i + 1].x - points[i].x);
            const auto dy = static_cast<float>(points[i + 1].y - points[i].y);
            const float len = std::sqrt((dx * dx) + (dy * dy));
            if(len > 0.f)
            {
                normals[i] = PointF(-dy / len, dx / len);
                if(!firstWithLength)
                    firstWithLength = i;
            } else if(i > 0)
            {
                normals[i] = normals[i - 1];
            }
        }
        if(!firstWithLength)
            return offsets;
        std::fill(normals.begin(), normals.begin() + static_cast<std::ptrdiff_t>(*firstWithLength),
                  normals[*firstWithLength]);

        offsets.front() = normals.front() * halfWidth;
        offsets.back() = normals.back() * halfWidth;
        for(size_t i = 1; i + 1 < points.size(); ++i)
        {
            const PointF sum = normals[i - 1] + normals[i];
            const float sumLength = std::sqrt((sum.x * sum.x) + (sum.y * sum.y));
            if(sumLength < MIN_NORMAL_LENGTH)
            {
                offsets[i] = normals[i] * halfWidth;
                continue;
            }
            const PointF mitre = sum / sumLength;
            // The mitre reaches the edges of both segments: half the width over the cosine of half the bend
            const float cosHalfBend = (mitre.x * normals[i].x) + (mitre.y * normals[i].y);
            offsets[i] = mitre * std::min(halfWidth / cosHalfBend, MITER_LIMIT * halfWidth);
        }
        return offsets;
    }

    /// The triangles a strip of GL draws through the vertices, in the order and winding it draws them
    void addStrip(Batch& batch, const std::vector<PointF>& vertices, const std::vector<uiTokens::Rgba>& colors)
    {
        RTTR_Assert(vertices.size() == colors.size());
        for(size_t i = 0; i + 2 < vertices.size(); ++i)
        {
            const size_t first = (i % 2 == 0) ? i : i + 1;
            const size_t second = (i % 2 == 0) ? i + 1 : i;
            batch.addTriangle({vertices[first], vertices[second], vertices[i + 2]},
                              {colors[first], colors[second], colors[i + 2]});
        }
    }

    /// A line through the points along the offsets of unit width: per point half the width inside the soft edges
    /// (inner) and up to their outside (outer). Three strips across the line: the soft left edge, the core, the soft
    /// right edge
    template<typename T_Point>
    void addLine(Batch& batch, const std::vector<T_Point>& points, const std::vector<PointF>& offsets,
                 const std::vector<float>& inner, const std::vector<float>& outer, uiTokens::Rgba color)
    {
        const uiTokens::Rgba clear = uiTokens::withAlpha(color, 0.f);
        const auto strip = [&](float fromSign, const std::vector<float>& from, uiTokens::Rgba fromColor, float toSign,
                               const std::vector<float>& to, uiTokens::Rgba toColor) {
            std::vector<PointF> vertices;
            std::vector<uiTokens::Rgba> colors;
            vertices.reserve(2 * points.size());
            colors.reserve(2 * points.size());
            for(size_t i = 0; i < points.size(); ++i)
            {
                const auto x = static_cast<float>(points[i].x);
                const auto y = static_cast<float>(points[i].y);
                const float f = fromSign * from[i], t = toSign * to[i];
                vertices.emplace_back(x + (offsets[i].x * f), y + (offsets[i].y * f));
                colors.push_back(fromColor);
                vertices.emplace_back(x + (offsets[i].x * t), y + (offsets[i].y * t));
                colors.push_back(toColor);
            }
            addStrip(batch, vertices, colors);
        };
        strip(1.f, outer, clear, 1.f, inner, color);
        strip(1.f, inner, color, -1.f, inner, color);
        strip(-1.f, inner, color, -1.f, outer, clear);
    }
} // namespace

std::vector<PointF> getPolylineOffsets(const std::vector<DrawPoint>& points, float halfWidth)
{
    return getOffsets(points, halfWidth);
}

void polyline(const std::vector<DrawPoint>& points, float width, uiTokens::Rgba color, float scale)
{
    if(points.size() < 2 || width <= 0.f || color.a == 0)
        return;
    // The line keeps its width: the soft edge reaches half a screen pixel into it and half a pixel out of it
    const float edge = 1.f / scale;
    const std::vector<float> inner(points.size(), std::max(0.f, (width - edge) / 2.f));
    const std::vector<float> outer(points.size(), (width + edge) / 2.f);
    Batch batch;
    addLine(batch, points, getOffsets(points, 1.f), inner, outer, color);
    batch.draw();
}

void taperedLine(const std::vector<PointF>& points, const std::vector<float>& widths, uiTokens::Rgba color, float scale)
{
    Batch batch;
    batch.taperedLine(points, widths, color, scale);
    batch.draw();
}

void glow(const PointF& centre, float radius, uiTokens::Rgba color)
{
    Batch batch;
    batch.glow(centre, radius, color);
    batch.draw();
}

void Batch::taperedLine(const std::vector<PointF>& points, const std::vector<float>& widths, uiTokens::Rgba color,
                        float scale)
{
    RTTR_Assert(widths.size() == points.size());
    if(points.size() < 2 || color.a == 0)
        return;
    const float edge = 1.f / scale;
    std::vector<float> inner(points.size()), outer(points.size());
    for(size_t i = 0; i < points.size(); ++i)
    {
        // Thinner than a screen pixel the line fades instead of thinning further, so tips do not flicker
        const float width = std::max(0.f, widths[i]);
        inner[i] = std::max(0.f, (width - edge) / 2.f);
        outer[i] = std::max(width, edge) / 2.f + (edge / 2.f);
    }
    addLine(*this, points, getOffsets(points, 1.f), inner, outer, color);
}

void Batch::glow(const PointF& centre, float radius, uiTokens::Rgba color)
{
    if(radius <= 0.f || color.a == 0)
        return;
    // The triangles of a fan round the centre
    const uiTokens::Rgba clear = uiTokens::withAlpha(color, 0.f);
    const auto getRim = [&](unsigned i) {
        const float angle = static_cast<float>(i) * 2.f * math::PI / CIRCLE_SEGMENTS;
        return PointF(centre.x + (radius * std::cos(angle)), centre.y + (radius * std::sin(angle)));
    };
    for(unsigned i = 0; i < CIRCLE_SEGMENTS; ++i)
        addTriangle({centre, getRim(i), getRim(i + 1)}, {color, clear, clear});
}

void Batch::addTriangle(const std::array<PointF, 3>& corners, const std::array<uiTokens::Rgba, 3>& colors)
{
    for(unsigned i = 0; i < corners.size(); ++i)
        addVertex(corners[i], colors[i]);
}

void Batch::addVertex(const PointF& pos, const uiTokens::Rgba color)
{
    positions_.push_back(pos.x);
    positions_.push_back(pos.y);
    colors_.insert(colors_.end(), {color.r, color.g, color.b, color.a});
}

void Batch::draw()
{
    if(positions_.empty())
        return;
    const UntexturedScope untextured;
    // The vertices come from memory: no buffer bound, the arrays of the caller back after the draw
    glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, positions_.data());
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, colors_.data());
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(positions_.size() / 2));
    glPopClientAttrib();
    positions_.clear();
    colors_.clear();
}

void fillGradientQuad(const std::array<PointF, 4>& corners, const std::array<uiTokens::Rgba, 4>& colors)
{
    const UntexturedScope untextured;
    glBegin(GL_QUADS);
    for(unsigned i = 0; i < corners.size(); ++i)
    {
        setColor(colors[i]);
        glVertex2f(corners[i].x, corners[i].y);
    }
    glEnd();
}

ScissorScope::ScissorScope(const RectF& rect)
{
    glGetIntegerv(GL_SCISSOR_BOX, old_.data());
    const float scale = getScale();
    const auto windowHeight = static_cast<float>(VIDEODRIVER.getWindowSize().height);
    const auto left = static_cast<GLint>(std::floor(rect.left * scale));
    const auto bottom = static_cast<GLint>(std::floor(windowHeight - rect.bottom * scale));
    glScissor(left, bottom, static_cast<GLsizei>(std::ceil(rect.right * scale)) - left,
              static_cast<GLsizei>(std::ceil(windowHeight - rect.top * scale)) - bottom);
}

ScissorScope::~ScissorScope()
{
    glScissor(old_[0], old_[1], old_[2], old_[3]);
}

} // namespace graphicsMod::uiPainter
