// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/CastShadow.internal.h"
#include "ogl/glBitmapItem.h"
#include "ogl/glSmartBitmap.h"
#include "libsiedler2/PixelBufferBGRA.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <numeric>
#include <unordered_map>
#include <vector>

namespace graphicsMod::castShadow::detail {

namespace {
    /// Height (sprite pixels) over which a shadow fades at least: low objects (figures, fields) keep their darkness
    constexpr float MIN_FADE_HEIGHT = 40.f;
    /// Columns (sprite pixels) between two points of the foot line of a body (Foot::Body)
    constexpr int BODY_STRIP = 4;

    /// Steepest rise to the right (rows per column) of the foot line of a body: a little above that of the edges of
    /// the ground in the isometric view (1/2). Eaves overhanging the right wall end much higher than it, but do not
    /// stand on the ground there: their shadow would start next to them instead of further right on the ground (the
    /// shadow falls to the right, that of eaves on the left lies under the body).
    constexpr float BODY_FOOT_SLOPE = 0.6f;

    /// Foot line of the body of a glSmartBitmap (bodyFoot), with what it was computed from: the address of a bitmap may
    /// be reused by another one after the caches of the loader were filled again
    struct BodyEdge
    {
        const void* firstItem;
        size_t numItems;
        Position origin;
        Extent size;
        std::shared_ptr<const BodyFoot> foot;
    };

    std::unordered_map<const glSmartBitmap*, BodyEdge>& bodyEdges()
    {
        static std::unordered_map<const glSmartBitmap*, BodyEdge> edges;
        return edges;
    }

    /// Every texel above the alpha of the baked shadow is part of the body
    std::shared_ptr<const BodyFoot> computeBodyFoot(const glSmartBitmap& bmp)
    {
        auto foot = std::make_shared<BodyFoot>();
        const Extent size = bmp.getSize();
        foot->width = static_cast<int>(size.x);
        foot->raise = 0;
        if(size.x == 0 || size.y == 0)
            return foot;
        const auto width = static_cast<uint16_t>(size.x), height = static_cast<uint16_t>(size.y);
        libsiedler2::PixelBufferBGRA buffer(width, height);
        bmp.drawTo(buffer);
        // The baked shadow has alpha 0x40
        const auto isBody = [&](unsigned x, unsigned y) { return buffer.get(x, y).getAlpha() > 0x40; };
        const std::vector<int> columnRaises = getLowerEdges(width, height, bmp.getOrigin().y, isBody);
        std::vector<int> raises;
        raises.reserve(width);
        for(const int raise : columnRaises)
        {
            if(raise != NO_EDGE)
                raises.push_back(raise);
        }
        if(!raises.empty())
        {
            auto median = raises.begin() + raises.size() / 2;
            std::nth_element(raises.begin(), median, raises.end());
            foot->raise = std::max(*median, 0);
        }
        // Lower edge per column, at least the median, then rising to the right at most BODY_FOOT_SLOPE
        std::vector<float> line(width);
        for(uint16_t x = 0; x < width; ++x)
            line[x] = static_cast<float>(std::max(columnRaises[x], foot->raise));
        for(uint16_t x = 1; x < width; ++x)
            line[x] = std::min(line[x], line[x - 1] + BODY_FOOT_SLOPE);
        // Points of the line: the highest of the columns around them (the strips between them lie on their columns)
        for(int column = 0;; column = std::min(column + BODY_STRIP, foot->width))
        {
            float raise = line[std::min(column, foot->width - 1)];
            for(int x = std::max(column - BODY_STRIP / 2, 0); x < std::min(column + BODY_STRIP / 2, foot->width); ++x)
                raise = std::max(raise, line[x]);
            foot->columns.push_back(column);
            foot->raises.push_back(raise);
            if(column == foot->width)
                break;
        }
        return foot;
    }

    /// Alpha of the vertex colour of a silhouette: the length of its shadow (world pixels) in the height buffer
    GLubyte lengthByte(float length)
    {
        constexpr float maxStep = 255.f;
        return toByte(length / (HEIGHT_UNIT * maxStep));
    }

    /// Appends the vertices of a quad of the silhouette: rows from y0 to y1 (y0 < y1) of the sprite quad q
    void addPart(std::vector<Vertex>& out, const Quad& q, const Params& p, float y0, float y1)
    {
        const float left = q.v[0], right = q.v[4], top = q.v[1], bottom = q.v[3];
        const float height = bottom - top;
        if(height <= 0.f || y1 <= y0)
            return;
        const float u0 = q.tc[0], u1 = q.tc[4];
        const float vTop = q.tc[1], vBottom = q.tc[3];
        const float fadeHeight = std::max(q.footY - top, MIN_FADE_HEIGHT);
        const frame::Sun sun = frame::getSun();
        const float shearX = sun.x * p.length * q.lengthScale, shearY = sun.y * p.length * q.lengthScale;
        // Corner rows: y and texture v
        const std::array<float, 2> ys = {y0, y1};
        std::array<Vertex, 4> corners;
        for(unsigned row = 0; row < 2; ++row)
        {
            const float y = ys[row];
            const float texV = vTop + (vBottom - vTop) * (y - top) / height;
            float h = q.footY - y;
            float darkness;
            float farShare;
            if(q.flat)
            {
                h = 0.f;
                darkness = q.lying ? p.strength * q.strengthScale * LYING_DARKNESS : q.darkness;
                farShare = q.lying ? LYING_SOFTNESS : 0.f;
            } else
            {
                h = std::max(h, 0.f);
                farShare = std::min(h / fadeHeight, 1.f);
                darkness = p.strength * q.strengthScale * (1.f - p.fade * farShare) * getBlendCast(q.share);
            }
            const float yOut = q.flat || y >= q.footY ? y : q.footY - shearY * h;
            const float dx = q.flat ? 0.f : shearX * h;
            const GLubyte r = toByte(darkness / COLOR_SCALE), g = toByte(darkness * farShare / COLOR_SCALE);
            const GLubyte a = lengthByte(getBlendLength(h * p.length * q.lengthScale, q.share));
            const GLubyte b = q.rock ? ROCK_EDGE_MARK : 0;
            // left, right
            corners[row == 0 ? 0 : 1] = Vertex{left + dx, yOut, u0, texV, r, g, b, a};
            corners[row == 0 ? 3 : 2] = Vertex{right + dx, yOut, u1, texV, r, g, b, a};
        }
        out.insert(out.end(), corners.begin(), corners.end());
    }

    /// Appends the vertices of a body standing on its foot line (Quad::bodyFoot): per strip of BODY_STRIP columns the
    /// rows above the line, sheared from it. Neighbouring strips share their corners, the silhouette has no gaps.
    void addBody(std::vector<Vertex>& out, const Quad& q, const Params& p)
    {
        const BodyFoot& foot = *q.bodyFoot;
        const float left = q.v[0], right = q.v[4], top = q.v[1], bottom = q.v[3];
        const float height = bottom - top;
        if(height <= 0.f || foot.width <= 0)
            return;
        const float u0 = q.tc[0], u1 = q.tc[4];
        const float vTop = q.tc[1], vBottom = q.tc[3];
        const float fadeHeight = std::max(q.footY - top, MIN_FADE_HEIGHT);
        const frame::Sun sun = frame::getSun();
        const float shearX = sun.x * p.length * q.lengthScale, shearY = sun.y * p.length * q.lengthScale;
        const auto corner = [&](size_t point, bool upper) {
            const float t = static_cast<float>(foot.columns[point]) / static_cast<float>(foot.width);
            const float footY = std::min(q.originY - foot.raises[point], bottom);
            const float y = upper ? std::min(top, footY) : footY;
            const float h = footY - y;
            const float farShare = std::min(h / fadeHeight, 1.f);
            const float darkness = p.strength * q.strengthScale * (1.f - p.fade * farShare);
            const GLubyte r = toByte(darkness / COLOR_SCALE), g = toByte(darkness * farShare / COLOR_SCALE);
            return Vertex{left + (right - left) * t + shearX * h,
                          footY - shearY * h,
                          u0 + (u1 - u0) * t,
                          vTop + (vBottom - vTop) * (y - top) / height,
                          r,
                          g,
                          0,
                          lengthByte(h * p.length * q.lengthScale)};
        };
        if(foot.columns.size() < 2)
            return;
        // Neighbouring strips share their corners: each computed once
        Vertex leftTop = corner(0, true), leftBottom = corner(0, false);
        for(size_t point = 0; point + 1 < foot.columns.size(); ++point)
        {
            const Vertex rightTop = corner(point + 1, true), rightBottom = corner(point + 1, false);
            // left top, left bottom, right bottom, right top
            out.insert(out.end(), {leftTop, leftBottom, rightBottom, rightTop});
            leftTop = rightTop;
            leftBottom = rightBottom;
        }
    }

    /// Appends the vertices of the pad of a ship (Quad::pad): the rows of its shadow bitmap from HULL_PAD_HEIGHT above
    /// the foot down, flat, the darkness fading upwards (getHullPad), soft (relative height 1: the blurred buffer)
    void addPad(std::vector<Vertex>& out, const Quad& q, const Params& p)
    {
        const float left = q.v[0], right = q.v[4], top = q.v[1], bottom = q.v[3];
        const float height = bottom - top;
        const float y0 = std::max(top, q.footY - HULL_PAD_HEIGHT);
        if(height <= 0.f || bottom <= y0)
            return;
        const float u0 = q.tc[0], u1 = q.tc[4];
        const float vTop = q.tc[1], vBottom = q.tc[3];
        const auto row = [&](float y) {
            const float darkness = p.strength * HULL_PAD_DARKNESS * getHullPad(q.footY - y);
            const GLubyte shade = toByte(darkness / COLOR_SCALE);
            const float texV = vTop + (vBottom - vTop) * (y - top) / height;
            return std::array<Vertex, 2>{Vertex{left, y, u0, texV, shade, shade, shade, 255},
                                         Vertex{right, y, u1, texV, shade, shade, shade, 255}};
        };
        // Rows: start of the pad, the foot (where the fading ends), the bottom of the bitmap
        std::array<float, 3> ys = {y0, std::clamp(q.footY, y0, bottom), bottom};
        for(unsigned i = 0; i + 1 < ys.size(); ++i)
        {
            if(ys[i + 1] <= ys[i])
                continue;
            const auto upper = row(ys[i]), lower = row(ys[i + 1]);
            // left top, left bottom, right bottom, right top
            out.insert(out.end(), {upper[0], lower[0], lower[1], upper[1]});
        }
    }

    /// s.order: the indices of the quads sorted by buffer (those of the buildings last), texture and pad, quads of
    /// equal ones in the order they were collected (as a stable sort): counting sort over the bytes of the key, the
    /// lowest byte first
    void sortQuads(State& s)
    {
        const size_t n = s.quads.size();
        s.sortKeys.resize(n);
        uint64_t maxKey = 0;
        for(size_t i = 0; i < n; i++)
        {
            const Quad& q = s.quads[i];
            s.sortKeys[i] = (static_cast<uint64_t>(q.ownBuffer ? 1u : 0u) << 63u)
                            | (static_cast<uint64_t>(q.texture) << 1u) | (q.pad ? 1u : 0u);
            maxKey = std::max(maxKey, s.sortKeys[i]);
        }
        sortByKeys(s.sortKeys, maxKey, s.order, s.sorted);
    }

    /// The second texture unit of the silhouette pass: the darkness times 1 - the ground mask of the texel, so the
    /// ground parts add nothing to the maximum. Its texture coordinates are State::groundCoords.
    void setGroundUnit(const State& s, const bool on)
    {
        glActiveTexture(GL_TEXTURE1);
        glClientActiveTexture(GL_TEXTURE1);
        if(on)
        {
            glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
            glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_MODULATE);
            glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_PREVIOUS);
            glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_RGB, GL_TEXTURE);
            glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_RGB, GL_ONE_MINUS_SRC_COLOR);
            glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_REPLACE);
            glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_PREVIOUS);
            glEnableClientState(GL_TEXTURE_COORD_ARRAY);
            glTexCoordPointer(2, GL_FLOAT, 0, s.groundCoords.data());
        } else
        {
            // Defaults of the texture environment
            glDisable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, 0);
            glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_MODULATE);
            glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_TEXTURE);
            glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_RGB, GL_PREVIOUS);
            glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_RGB, GL_SRC_COLOR);
            glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_MODULATE);
            glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_TEXTURE);
            glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
            glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        }
        glClientActiveTexture(GL_TEXTURE0);
        glActiveTexture(GL_TEXTURE0);
    }

    /// Binds the ground mask of a run to the unit of setGroundUnit (0: none, the unit passes the darkness on)
    void bindGround(const GLuint ground)
    {
        glActiveTexture(GL_TEXTURE1);
        if(ground)
        {
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, ground);
        } else
            glDisable(GL_TEXTURE_2D);
        glActiveTexture(GL_TEXTURE0);
    }
} // namespace

std::shared_ptr<const BodyFoot> bodyFoot(const glSmartBitmap& bmp)
{
    const std::vector<glBitmapItem>& items = bmp.getItems();
    const void* firstItem = items.empty() ? nullptr : items.front().bmp;
    BodyEdge& edge = bodyEdges()[&bmp];
    if(!edge.foot || edge.firstItem != firstItem || edge.numItems != items.size() || edge.origin != bmp.getOrigin()
       || edge.size != bmp.getSize())
        edge = BodyEdge{firstItem, items.size(), bmp.getOrigin(), bmp.getSize(), computeBodyFoot(bmp)};
    return edge.foot;
}

void sortByKeys(const std::vector<uint64_t>& keys, const uint64_t maxKey, std::vector<unsigned>& order,
                std::vector<unsigned>& sorted)
{
    const size_t n = keys.size();
    order.resize(n);
    std::iota(order.begin(), order.end(), 0u);
    sorted.resize(n);
    for(unsigned shift = 0; shift < 64 && (maxKey >> shift) != 0; shift += 8)
    {
        std::array<size_t, 257> start{};
        for(const unsigned i : order)
            start[((keys[i] >> shift) & 0xFF) + 1]++;
        for(size_t b = 1; b < start.size(); b++)
            start[b] += start[b - 1];
        for(const unsigned i : order)
            sorted[start[(keys[i] >> shift) & 0xFF]++] = i;
        order.swap(sorted);
    }
}

void buildVertices(State& s, const Params& p, std::vector<Run>& runs)
{
    sortQuads(s);
    s.vertices.clear();
    s.vertices.reserve(s.quads.size() * 8);
    s.groundCoords.clear();
    const bool withGround = std::any_of(s.quads.begin(), s.quads.end(), [](const Quad& q) { return q.ground; });
    runs.clear();
    for(const unsigned i : s.order)
    {
        const Quad& q = s.quads[i];
        const float top = q.v[1], bottom = q.v[3];
        const size_t before = s.vertices.size();
        if(q.pad)
            addPad(s.vertices, q, p);
        else if(q.bodyFoot)
            addBody(s.vertices, q, p);
        else if(q.flat || (q.footY <= top && !q.body))
            addPart(s.vertices, q, p, top, bottom);
        else
        {
            // Above the foot: sheared; below it: where it is (hidden by the sprite, it only darkens soft edges),
            // except for a body standing on its lower edge (the ground between its parts stays lit)
            addPart(s.vertices, q, p, top, std::min(q.footY, bottom));
            if(q.footY < bottom && !q.body)
                addPart(s.vertices, q, p, std::max(q.footY, top), bottom);
        }
        const auto added = static_cast<unsigned>((s.vertices.size() - before) / 4);
        if(!added)
            continue;
        if(withGround)
        {
            for(size_t v = before; v < s.vertices.size(); ++v)
            {
                s.groundCoords.push_back(s.vertices[v].u * q.groundScale.x);
                s.groundCoords.push_back(s.vertices[v].v * q.groundScale.y);
            }
        }
        if(runs.empty() || runs.back().texture != q.texture || runs.back().pad != q.pad
           || runs.back().ground != q.ground || runs.back().ownBuffer != q.ownBuffer)
            runs.push_back(Run{q.texture, q.pad, q.ground, q.ownBuffer, added});
        else
            runs.back().count += added;
    }
}

void drawSilhouettes(const State& s, const std::vector<Run>& runs, const bool buildingBuffer, const bool scissor)
{
    const Gl& gl = s.gl;
    std::array<GLfloat, 4> clearColor{};
    glGetFloatv(GL_COLOR_CLEAR_VALUE, clearColor.data());
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0.f, 0.f, 0.f, 0.f);
    if(buildingBuffer)
    {
        gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, gl.buildingSharpFbo.get());
        glClear(GL_COLOR_BUFFER_BIT);
    }
    gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, gl.sharpFbo.get());
    glClear(GL_COLOR_BUFFER_BIT);
    glClearColor(clearColor[0], clearColor[1], clearColor[2], clearColor[3]);
    if(scissor)
        glEnable(GL_SCISSOR_TEST);
    // The scale is set here: the terrain leaves its own (Modulate2x, or 1 with GL4ES) set
    GLfloat prevRgbScale = 1.f;
    glGetTexEnvfv(GL_TEXTURE_ENV, GL_RGB_SCALE, &prevRgbScale);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
    glTexEnvf(GL_TEXTURE_ENV, GL_RGB_SCALE, COLOR_SCALE);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_REPLACE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_PRIMARY_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_REPLACE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_TEXTURE);
    glAlphaFunc(GL_GREATER, BODY_MIN_ALPHA);
    glBlendEquation(GL_MAX);
    if(!s.vertices.empty())
    {
        const Vertex* base = s.vertices.data();
        glEnableClientState(GL_COLOR_ARRAY);
        glVertexPointer(2, GL_FLOAT, sizeof(Vertex), &base->x);
        glTexCoordPointer(2, GL_FLOAT, sizeof(Vertex), &base->u);
        glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(Vertex), &base->r);
        const bool groundUnit = !s.groundCoords.empty();
        if(groundUnit)
            setGroundUnit(s, true);
        unsigned first = 0;
        bool padTest = false;
        GLuint ground = 0;
        bool inBuildingBuffer = false;
        for(const Run& run : runs)
        {
            if(buildingBuffer && run.ownBuffer && !inBuildingBuffer)
            {
                inBuildingBuffer = true;
                gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, gl.buildingSharpFbo.get());
            }
            if(run.pad != padTest)
            {
                padTest = run.pad;
                glAlphaFunc(GL_GREATER, padTest ? HULL_PAD_MIN_ALPHA : BODY_MIN_ALPHA);
            }
            if(groundUnit && run.ground != ground)
            {
                ground = run.ground;
                bindGround(ground);
            }
            glBindTexture(GL_TEXTURE_2D, run.texture);
            glDrawArrays(GL_QUADS, static_cast<GLint>(first * 4), static_cast<GLsizei>(run.count * 4));
            first += run.count;
        }
        if(groundUnit)
            setGroundUnit(s, false);
        glDisableClientState(GL_COLOR_ARRAY);
    }
    glBlendEquation(GL_FUNC_ADD);
    glAlphaFunc(GL_GREATER, 0.f);
    // Defaults as set by VideoDriverWrapper::Initialize and expected by TerrainRenderer (as captureMask::end)
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_MODULATE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_TEXTURE);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_MODULATE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_TEXTURE);
    glTexEnvf(GL_TEXTURE_ENV, GL_RGB_SCALE, prevRgbScale);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
}
} // namespace graphicsMod::castShadow::detail

namespace graphicsMod::castShadow {

std::vector<int> getLowerEdges(const unsigned width, const unsigned height, const int originY,
                               const std::function<bool(unsigned x, unsigned y)>& isBody)
{
    std::vector<int> edges(width, NO_EDGE);
    for(unsigned x = 0; x < width; ++x)
    {
        for(unsigned y = height; y-- > 0;)
        {
            if(isBody(x, y))
            {
                edges[x] = originY - (static_cast<int>(y) + 1);
                break;
            }
        }
    }
    return edges;
}

} // namespace graphicsMod::castShadow
