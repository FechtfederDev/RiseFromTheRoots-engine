// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiPainter.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/core/MathHelpers.h"
#include <glad/glad.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace graphicsMod::uiPainter {

namespace {
    /// Segments of a quarter circle: the radii are a few pixels, more would not be seen
    constexpr unsigned CORNER_SEGMENTS = 4;
    constexpr unsigned NUM_OUTLINE_POINTS = 4 * (CORNER_SEGMENTS + 1);
    /// Layers of a shadow: each spreads it a bit further with a part of its opacity
    constexpr unsigned SHADOW_LAYERS = 6;

    struct Point
    {
        constexpr Point() : x(0.f), y(0.f) {}
        constexpr Point(float px, float py) : x(px), y(py) {}
        float x, y;
    };
    using Outline = std::array<Point, NUM_OUTLINE_POINTS>;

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
    const Outline outline = getOutline(rect, radius);
    const UntexturedScope untextured;
    setColor(color);
    glBegin(GL_TRIANGLE_FAN);
    glVertex2f((rect.left + rect.right) / 2.f, (rect.top + rect.bottom) / 2.f);
    for(const Point& pt : outline)
        glVertex2f(pt.x, pt.y);
    glVertex2f(outline.front().x, outline.front().y);
    glEnd();
}

void strokeRoundRect(const RectF& rect, float radius, float width, uiTokens::Rgba color)
{
    if(color.a == 0 || width <= 0.f || rect.getWidth() <= 2.f * width || rect.getHeight() <= 2.f * width)
        return;
    const Outline outer = getOutline(rect, radius);
    const Outline inner = getOutline(rect.grown(-width), std::max(0.f, radius - width));
    const UntexturedScope untextured;
    setColor(color);
    glBegin(GL_TRIANGLE_STRIP);
    for(unsigned i = 0; i <= NUM_OUTLINE_POINTS; ++i)
    {
        const unsigned idx = i % NUM_OUTLINE_POINTS;
        glVertex2f(outer[idx].x, outer[idx].y);
        glVertex2f(inner[idx].x, inner[idx].y);
    }
    glEnd();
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

void texturedRect(const RectF& rect, const RectF& texCoords, unsigned texture, uiTokens::Rgba color)
{
    if(!texture || color.a == 0 || rect.getWidth() <= 0.f || rect.getHeight() <= 0.f)
        return;
    VIDEODRIVER.bindTexture(texture);
    const bool isCulling = glIsEnabled(GL_CULL_FACE) == GL_TRUE;
    if(isCulling)
        glDisable(GL_CULL_FACE);
    setColor(color);
    glBegin(GL_QUADS);
    glTexCoord2f(texCoords.left, texCoords.top);
    glVertex2f(rect.left, rect.top);
    glTexCoord2f(texCoords.left, texCoords.bottom);
    glVertex2f(rect.left, rect.bottom);
    glTexCoord2f(texCoords.right, texCoords.bottom);
    glVertex2f(rect.right, rect.bottom);
    glTexCoord2f(texCoords.right, texCoords.top);
    glVertex2f(rect.right, rect.top);
    glEnd();
    if(isCulling)
        glEnable(GL_CULL_FACE);
}

} // namespace graphicsMod::uiPainter
