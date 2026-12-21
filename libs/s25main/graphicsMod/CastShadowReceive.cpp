// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/CastShadow.internal.h"
#include "graphicsMod/EffectBatch.h"
#include "graphicsMod/core/FrameProfile.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/core/StreamArrays.h"
#include "graphicsMod/frame/FrameContext.h"
#include "s25util/Log.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <stdexcept>
#include <tuple>
#include <vector>

namespace graphicsMod::castShadow::detail {

namespace {
    /// Texels of the height buffer around the place a point casts onto whose own silhouette may be higher (the
    /// maximum within a texel and the linear sampling)
    constexpr float HEIGHT_SPREAD_TEXELS = 2.f;
    /// Smallest vertical component of the sun the spread is computed with (a sun from the side shears along the rows)
    constexpr float MIN_SUN_Y = 0.05f;

    // The silhouettes into the height buffer: the length of the shadow of each of their points, the maximum of all
    const graphicsMod::glsl::Source HEIGHT_VERTEX_SHADER("light/CastShadow.height.vert.glsl");
    const graphicsMod::glsl::Source HEIGHT_SHADER("light/CastShadow.height.frag.glsl");

    // The visible sprites in the order drawn: per pixel the shadow of the other objects on it
    const graphicsMod::glsl::Source RECEIVE_VERTEX_SHADER("light/CastShadow.receive.vert.glsl");
    const graphicsMod::glsl::Source RECEIVE_SHADER("light/CastShadow.receive.frag.glsl");

    // getEffectCover: the alpha of the effects into that of the snapshot of the ground (cleared when the objects began)
    void bindCover()
    {
        State& s = state();
        glGetIntegerv(glFramebuffer::FRAMEBUFFER_BINDING, &s.coverPrevFbo);
        s.gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, s.gl.groundFbo.get());
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
    }
    void blendCover() { glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); }
    void unbindCover()
    {
        const State& s = state();
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        s.gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, static_cast<GLuint>(s.coverPrevFbo));
    }
    constexpr effectBatch::Cover EFFECT_COVER = {bindCover, blendCover, unbindCover};

    /// Appends the vertices of a visible sprite for the receive pass: the rows above its foot (per strip of the foot
    /// line of a body) with the place their sun ray meets the ground as the silhouette is sheared, the rows below it
    /// in place at the height 0
    void addSeen(std::vector<ReceiveVertex>& out, const Quad& q, const Params& p, const frame::Sun& sun)
    {
        const float left = q.v[0], right = q.v[4], top = q.v[1], bottom = q.v[3];
        const float height = bottom - top;
        if(height <= 0.f)
            return;
        const float u0 = q.tc[0], u1 = q.tc[4];
        const float vTop = q.tc[1], vBottom = q.tc[3];
        const float length = p.length * q.lengthScale;
        const auto vertex = [&](float t, float y, float footY) {
            const float x = left + (right - left) * t;
            const float h = std::max(footY - y, 0.f);
            return ReceiveVertex{x,
                                 y,
                                 u0 + (u1 - u0) * t,
                                 vTop + (vBottom - vTop) * (y - top) / height,
                                 x + sun.x * length * h,
                                 y < footY ? footY - sun.y * length * h : y,
                                 h,
                                 length};
        };
        // A strip from t0 to t1 standing on footY0..footY1: above the line and below it
        const auto strip = [&](float t0, float t1, float footY0, float footY1) {
            const float upper0 = std::min(top, footY0), upper1 = std::min(top, footY1);
            if(upper0 < footY0 || upper1 < footY1)
                out.insert(out.end(), {vertex(t0, upper0, footY0), vertex(t0, footY0, footY0),
                                       vertex(t1, footY1, footY1), vertex(t1, upper1, footY1)});
            const float lower0 = std::clamp(footY0, top, bottom), lower1 = std::clamp(footY1, top, bottom);
            if(lower0 < bottom || lower1 < bottom)
                out.insert(out.end(), {vertex(t0, lower0, footY0), vertex(t0, bottom, footY0),
                                       vertex(t1, bottom, footY1), vertex(t1, lower1, footY1)});
        };
        if(!q.bodyFoot)
        {
            strip(0.f, 1.f, q.footY, q.footY);
            return;
        }
        const BodyFoot& foot = *q.bodyFoot;
        const auto t = [&foot](size_t i) {
            return static_cast<float>(foot.columns[i]) / static_cast<float>(foot.width);
        };
        const auto footY = [&](size_t i) { return std::min(q.originY - foot.raises[i], bottom); };
        for(size_t point = 0; point + 1 < foot.columns.size(); ++point)
            strip(t(point), t(point + 1), footY(point), footY(point + 1));
    }

    /// Vertices of the visible sprites in the order drawn, runs of the same texture and alpha test drawn together
    void buildReceiveVertices(State& s, const Params& p, const bool sorted)
    {
        s.receiveVertices.clear();
        s.receiveRuns.clear();
        s.receiveDepths.clear();
        // Sorted: by texture and alpha test, the later sprite in front of the earlier by its depth
        if(sorted)
        {
            s.sortKeys.resize(s.seen.size());
            uint64_t maxKey = 0;
            for(size_t i = 0; i < s.seen.size(); i++)
            {
                s.sortKeys[i] = (static_cast<uint64_t>(s.seen[i].texture) << 8u) | toByte(s.seen[i].alphaMin);
                maxKey = std::max(maxKey, s.sortKeys[i]);
            }
            sortByKeys(s.sortKeys, maxKey, s.seenOrder, s.sorted);
        } else
        {
            s.seenOrder.resize(s.seen.size());
            std::iota(s.seenOrder.begin(), s.seenOrder.end(), 0u);
        }
        const auto count = static_cast<float>(s.seen.size() + 1);
        const frame::Sun sun = frame::getSun();
        for(const unsigned i : s.seenOrder)
        {
            const Quad& q = s.seen[i];
            const size_t before = s.receiveVertices.size();
            addSeen(s.receiveVertices, q, p, sun);
            if(sorted)
                s.receiveDepths.resize(s.receiveVertices.size(), 1.f - static_cast<float>(i + 1) / count);
            const auto added = static_cast<unsigned>((s.receiveVertices.size() - before) / QUAD_VERTICES);
            if(!added)
                continue;
            if(s.receiveRuns.empty() || s.receiveRuns.back().texture != q.texture
               || s.receiveRuns.back().alphaMin != q.alphaMin)
                s.receiveRuns.push_back(ReceiveRun{q.texture, q.alphaMin, added});
            else
                s.receiveRuns.back().count += added;
        }
    }
} // namespace

const effectBatch::Cover& effectCover()
{
    return EFFECT_COVER;
}

void collectReceiver(State& s, ReceiverDraw draw, const frame::SpriteArrays* arrays)
{
    const auto [vp, tp] = spriteArrays(arrays);
    if(!vp || !tp || draw.count <= 0 || s.silent)
        return;
    const auto n = static_cast<size_t>(draw.count);
    draw.first = static_cast<GLint>(s.receiverPos.size() / 2);
    s.receivers.push_back(draw);
    const auto* pos = static_cast<const GLfloat*>(vp);
    const auto* tc = static_cast<const GLfloat*>(tp);
    s.receiverPos.insert(s.receiverPos.end(), pos, pos + 2 * n);
    s.receiverTexCoords.insert(s.receiverTexCoords.end(), tc, tc + 2 * n);
    const bool given = arrays && arrays->vertices && arrays->texCoords;
    const GLvoid* cp = nullptr;
    if(given)
        cp = arrays->colors;
    else if(glIsEnabled(GL_COLOR_ARRAY) == GL_TRUE)
    {
        GLvoid* p = nullptr;
        glGetPointerv(GL_COLOR_ARRAY_POINTER, &p);
        cp = p;
    }
    if(cp)
    {
        const auto* colors = static_cast<const GLubyte*>(cp);
        s.receiverColors.insert(s.receiverColors.end(), colors, colors + 4 * n);
    } else
    {
        std::array<GLubyte, 4> color{};
        if(given)
            color = arrays->color;
        else
        {
            std::array<GLfloat, 4> current{};
            glGetFloatv(GL_CURRENT_COLOR, current.data());
            std::transform(current.begin(), current.end(), color.begin(), toByte);
        }
        for(size_t i = 0; i < n; ++i)
            s.receiverColors.insert(s.receiverColors.end(), color.begin(), color.end());
    }
}

void drawReceivers(State& s)
{
    if(s.receivers.empty())
        return;
    Gl& gl = s.gl;
    GLint prevFbo = 0;
    glGetIntegerv(glFramebuffer::FRAMEBUFFER_BINDING, &prevFbo);
    gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, gl.groundFbo.get());
    // (its alpha keeps the cover of the effects)
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, s.receiverPos.data());
    glTexCoordPointer(2, GL_FLOAT, 0, s.receiverTexCoords.data());
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, s.receiverColors.data());
    for(const ReceiverDraw& d : s.receivers)
    {
        glBindTexture(GL_TEXTURE_2D, d.texture);
        glAlphaFunc(GL_GREATER, d.alphaMin);
        glDrawArrays(GL_QUADS, d.first, d.count);
    }
    glAlphaFunc(GL_GREATER, 0.f);
    glDisableClientState(GL_COLOR_ARRAY);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, static_cast<GLuint>(prevFbo));
    glBindTexture(GL_TEXTURE_2D, 0);
    VIDEODRIVER.bindTexture(0);
}

void drawCover(State& s)
{
    if(s.covers.empty())
        return;
    std::sort(s.covers.begin(), s.covers.end(), [](const ReceiverDraw& a, const ReceiverDraw& b) {
        return std::tie(a.texture, a.alphaMin, a.first) < std::tie(b.texture, b.alphaMin, b.first);
    });
    s.coverSorted.clear();
    for(const ReceiverDraw& d : s.covers)
        s.coverSorted.insert(s.coverSorted.end(), s.coverVertices.begin() + d.first,
                             s.coverVertices.begin() + d.first + d.count);
    Gl& gl = s.gl;
    GLint prevFbo = 0;
    glGetIntegerv(glFramebuffer::FRAMEBUFFER_BINDING, &prevFbo);
    const bool blend = glIsEnabled(GL_BLEND) == GL_TRUE;
    const bool alphaTest = glIsEnabled(GL_ALPHA_TEST) == GL_TRUE;
    gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, gl.groundFbo.get());
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
    glEnable(GL_BLEND);
    glEnable(GL_ALPHA_TEST);
    blendCover();
    glEnableClientState(GL_COLOR_ARRAY);
    // (the trees were collected by the sprite batch: there are buffer objects)
    if(!gl.coverBuffer.isValid())
        gl.coverBuffer.create();
    glBindBuffer(GL_ARRAY_BUFFER, gl.coverBuffer.get());
    streamArrays::bufferData(GL_ARRAY_BUFFER, s.coverSorted.size() * sizeof(spriteBatch::Vertex), s.coverSorted.data(),
                             GL_STREAM_DRAW);
    const auto offset = [](const size_t bytes) { return reinterpret_cast<const GLvoid*>(bytes); };
    constexpr GLsizei stride = sizeof(spriteBatch::Vertex);
    glVertexPointer(2, GL_FLOAT, stride, offset(offsetof(spriteBatch::Vertex, x)));
    glTexCoordPointer(2, GL_FLOAT, stride, offset(offsetof(spriteBatch::Vertex, u)));
    glColorPointer(4, GL_UNSIGNED_BYTE, stride, offset(offsetof(spriteBatch::Vertex, color)));
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    GLint first = 0;
    for(auto it = s.covers.begin(); it != s.covers.end();)
    {
        GLsizei count = 0;
        const ReceiverDraw& d = *it;
        for(; it != s.covers.end() && it->texture == d.texture && it->alphaMin == d.alphaMin; ++it) //-V550
            count += it->count;
        glBindTexture(GL_TEXTURE_2D, d.texture);
        // (with the soft edge they are drawn with, spriteBatch::bindSoftEdge)
        glAlphaFunc(GL_GREATER, spriteBatch::bindSoftEdge(d.alphaMin) ? 0.f : d.alphaMin);
        glDrawArrays(GL_QUADS, first, count);
        first += count;
    }
    spriteBatch::unbindSoftEdge();
    glDisableClientState(GL_COLOR_ARRAY);
    glAlphaFunc(GL_GREATER, 0.f);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if(!blend)
        glDisable(GL_BLEND);
    if(!alphaTest)
        glDisable(GL_ALPHA_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glBindTexture(GL_TEXTURE_2D, 0);
    VIDEODRIVER.bindTexture(0);
    gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, static_cast<GLuint>(prevFbo));
}

bool ensureReceive(Gl& gl)
{
    if(!gl.receiveTried)
    {
        gl.receiveTried = true;
        try
        {
            gl.heightProgram =
              graphicsMod::glProgram::build(HEIGHT_VERTEX_SHADER, HEIGHT_SHADER, "cast shadow shader (height vertex)",
                                            "cast shadow shader (height)", "cast shadow shader (link height)");
            GLuint program = gl.heightProgram.get();
            gl.heightTex = glGetUniformLocation(program, "uTex");
            gl.heightGround = glGetUniformLocation(program, "uGround");
            gl.heightGroundOn = glGetUniformLocation(program, "uGroundOn");
            gl.heightAlphaMin = glGetUniformLocation(program, "uAlphaMin");
            gl.receiveProgram = graphicsMod::glProgram::build(
              RECEIVE_VERTEX_SHADER, RECEIVE_SHADER, "cast shadow shader (receive vertex)",
              "cast shadow shader (receive)", "cast shadow shader (link receive)");
            program = gl.receiveProgram.get();
            gl.rcvTex = glGetUniformLocation(program, "uTex");
            gl.rcvAlphaMin = glGetUniformLocation(program, "uAlphaMin");
            gl.rcvHeight = glGetUniformLocation(program, "uHeight");
            gl.rcvHeightScale = glGetUniformLocation(program, "uHeightScale");
            gl.rcvMargin = glGetUniformLocation(program, "uMargin");
            gl.rcvRamp = glGetUniformLocation(program, "uRamp");
            gl.rcvDarknessScale = glGetUniformLocation(program, "uDarknessScale");
            gl.rcvDepthOn = glGetUniformLocation(program, "uDepthOn");
        } catch(const std::exception& e)
        {
            gl.heightProgram.reset();
            gl.receiveProgram.reset();
            LOG.write("Cast shadows: the objects take on no shadows of others: %1%\n") % e.what();
        }
    }
    if(!gl.heightProgram.isValid() || !gl.receiveProgram.isValid())
        return false;
    if(gl.receiveWidth == gl.width && gl.receiveHeight == gl.height)
        return true;
    GLint prevFbo = 0;
    glGetIntegerv(glFramebuffer::FRAMEBUFFER_BINDING, &prevFbo);
    try
    {
        gl.casterHeight = makeTexture(gl.width, gl.height, GL_LINEAR);
        gl.receivedShadow = makeTexture(gl.width, gl.height, GL_NEAREST);
        gl.heightBlurA = makeTexture((gl.width + 1) / 2, (gl.height + 1) / 2, GL_LINEAR);
        gl.heightBlurB = makeTexture((gl.width + 1) / 2, (gl.height + 1) / 2, GL_LINEAR);
        gl.receivedShadowFbo = makeFramebuffer(gl.fb, gl.receivedShadow.get());
        gl.heightBlurAFbo = makeFramebuffer(gl.fb, gl.heightBlurA.get());
        gl.heightBlurBFbo = makeFramebuffer(gl.fb, gl.heightBlurB.get());
        gl.casterHeightFbo = makeFramebuffer(gl.fb, gl.casterHeight.get());
        if(!gl.casterDepth.isValid())
            gl.casterDepth.create(gl.fb);
        gl.fb.bindRenderbuffer(glFramebuffer::RENDERBUFFER, gl.casterDepth.get());
        gl.fb.renderbufferStorage(glFramebuffer::RENDERBUFFER, GL_DEPTH_COMPONENT24, gl.width, gl.height);
        gl.fb.bindRenderbuffer(glFramebuffer::RENDERBUFFER, 0);
        gl.fb.framebufferRenderbuffer(glFramebuffer::FRAMEBUFFER, glFramebuffer::DEPTH_ATTACHMENT,
                                      glFramebuffer::RENDERBUFFER, gl.casterDepth.get());
        if(!gl.fb.isComplete("cast shadow height"))
            throw std::runtime_error("cast shadow: height buffer incomplete");
        gl.receivedDepthFbo = makeFramebuffer(gl.fb, gl.receivedShadow.get());
        gl.fb.framebufferRenderbuffer(glFramebuffer::FRAMEBUFFER, glFramebuffer::DEPTH_ATTACHMENT,
                                      glFramebuffer::RENDERBUFFER, gl.casterDepth.get());
        if(!gl.fb.isComplete("cast shadow received"))
            throw std::runtime_error("cast shadow: buffer of the received shadow incomplete");
        gl.receiveWidth = gl.width;
        gl.receiveHeight = gl.height;
    } catch(const std::exception& e)
    {
        LOG.write("Cast shadows: the objects take on no shadows of others: %1%\n") % e.what();
        gl.receiveWidth = gl.receiveHeight = 0;
    }
    gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, static_cast<GLuint>(prevFbo));
    glBindTexture(GL_TEXTURE_2D, 0);
    VIDEODRIVER.bindTexture(0);
    return gl.receiveWidth == gl.width && gl.receiveHeight == gl.height;
}

void drawHeights(State& s, const std::vector<Run>& runs)
{
    Gl& gl = s.gl;
    gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, gl.casterHeightFbo.get());
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_BLEND);
    glPushAttrib(GL_DEPTH_BUFFER_BIT);
    glDepthMask(GL_TRUE);
    clearBuffer(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if(s.vertices.empty())
    {
        glPopAttrib();
        return;
    }
    // The highest caster wins (its depth is 1 - its length), its darkness comes with it
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glUseProgram(gl.heightProgram.get());
    glUniform1i(gl.heightTex, 0);
    glUniform1i(gl.heightGround, 1);
    glUniform1f(gl.heightAlphaMin, BODY_MIN_ALPHA);
    const Vertex* base = s.vertices.data();
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(2, GL_FLOAT, sizeof(Vertex), &base->x);
    glTexCoordPointer(2, GL_FLOAT, sizeof(Vertex), &base->u);
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(Vertex), &base->r);
    const bool groundCoords = !s.groundCoords.empty();
    if(groundCoords)
    {
        glClientActiveTexture(GL_TEXTURE1);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glTexCoordPointer(2, GL_FLOAT, 0, s.groundCoords.data());
        glClientActiveTexture(GL_TEXTURE0);
    }
    unsigned first = 0;
    for(const Run& run : runs)
    {
        // The pads of ships lie flat on the water
        if(!run.pad)
        {
            // The ground parts cast nothing here either
            const bool ground = run.ground && groundCoords;
            glUniform1f(gl.heightGroundOn, ground ? 1.f : 0.f);
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, ground ? run.ground : 0);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, run.texture);
            glDrawArrays(GL_QUADS, static_cast<GLint>(first * QUAD_VERTICES),
                         static_cast<GLsizei>(run.count * QUAD_VERTICES));
        }
        first += run.count;
    }
    if(groundCoords)
    {
        glClientActiveTexture(GL_TEXTURE1);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        glClientActiveTexture(GL_TEXTURE0);
    }
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glDisableClientState(GL_COLOR_ARRAY);
    glUseProgram(0);
    glPopAttrib();
}

void drawReceived(State& s, const Params& p, const GLuint heights, const float scale)
{
    Gl& gl = s.gl;
    const bool sorted = s.receiveSorted;
    {
        const frameProfile::Scope profileBuild(frameProfile::ShadowReceiveBuild);
        buildReceiveVertices(s, p, sorted);
    }
    const GLuint target = sorted ? gl.receivedDepthFbo.get() : gl.receivedShadowFbo.get();
    if(s.hasCover)
    {
        // The cover of the effects from the snapshot of the ground into the alpha, the colour cleared
        gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, gl.groundFbo.get());
        glBindTexture(GL_TEXTURE_2D, gl.receivedShadow.get());
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, gl.width, gl.height);
        glBindTexture(GL_TEXTURE_2D, 0);
        VIDEODRIVER.bindTexture(0);
        gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, target);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
        clearBuffer(GL_COLOR_BUFFER_BIT);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    } else
    {
        gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, target);
        clearBuffer(GL_COLOR_BUFFER_BIT);
    }
    s.hasReceived = true;
    if(s.receiveVertices.empty())
        return;
    if(sorted)
    {
        glPushAttrib(GL_DEPTH_BUFFER_BIT);
        glDepthMask(GL_TRUE);
        clearBuffer(GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glClientActiveTexture(GL_TEXTURE2);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glTexCoordPointer(1, GL_FLOAT, 0, s.receiveDepths.data());
        glClientActiveTexture(GL_TEXTURE0);
    }
    // (the alpha keeps the cover of the effects)
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    constexpr float maxStep = 255.f;
    const float sunY = std::max(std::abs(frame::getSun().y), MIN_SUN_Y);
    glUseProgram(gl.receiveProgram.get());
    glUniform1i(gl.rcvTex, 0);
    glUniform1i(gl.rcvHeight, 1);
    glUniform1f(gl.rcvHeightScale, HEIGHT_UNIT * maxStep);
    glUniform1f(gl.rcvDarknessScale, COLOR_SCALE);
    // One texel of the screen upwards is 1 / (scale * sunY) of length, the steps of the buffer come on top
    glUniform1f(gl.rcvMargin, HEIGHT_SPREAD_TEXELS / (scale * sunY) + HEIGHT_UNIT);
    glUniform1f(gl.rcvRamp, getReceiveRamp());
    glUniform1f(gl.rcvDepthOn, sorted ? 1.f : 0.f);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, heights);
    glActiveTexture(GL_TEXTURE0);
    const ReceiveVertex* base = s.receiveVertices.data();
    glVertexPointer(2, GL_FLOAT, sizeof(ReceiveVertex), &base->x);
    glTexCoordPointer(2, GL_FLOAT, sizeof(ReceiveVertex), &base->u);
    glClientActiveTexture(GL_TEXTURE1);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glTexCoordPointer(4, GL_FLOAT, sizeof(ReceiveVertex), &base->landsX);
    glClientActiveTexture(GL_TEXTURE0);
    unsigned first = 0;
    for(const ReceiveRun& run : s.receiveRuns)
    {
        glUniform1f(gl.rcvAlphaMin, run.alphaMin);
        glBindTexture(GL_TEXTURE_2D, run.texture);
        glDrawArrays(GL_QUADS, static_cast<GLint>(first * QUAD_VERTICES),
                     static_cast<GLsizei>(run.count * QUAD_VERTICES));
        first += run.count;
    }
    glClientActiveTexture(GL_TEXTURE1);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    if(sorted)
    {
        glClientActiveTexture(GL_TEXTURE2);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        glPopAttrib();
    }
    glClientActiveTexture(GL_TEXTURE0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glUseProgram(0);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
}

} // namespace graphicsMod::castShadow::detail
