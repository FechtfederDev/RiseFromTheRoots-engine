// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/CastShadow.internal.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/FrameProfile.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "s25util/Log.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace graphicsMod::castShadow::detail {

namespace {
    // Full screen passes, position in clip space
    const graphicsMod::glsl::Source VERTEX_SHADER("light/CastShadow.vert.glsl");

    // 9 taps of a Gaussian with linear sampling, one direction
    const graphicsMod::glsl::Source BLUR_SHADER("light/CastShadow.blur.frag.glsl");

    // uFrame: the frame after the objects, uGround: the frame before them (terrain and roads), uSharp: the silhouettes
    // (r darkness, g darkness * relative height, b darkness of the pads of ships, EDGE_MARK of the nature of the map),
    // uSoft: the same blurred. Only pixels the objects left untouched get the shadow; near the foot it is sharp,
    // towards the far end the blurred one. In the pad of a ship and in the shadow of the nature of the map, the
    // outermost pixels of an object next to the ground (its soft edge, partly ground) get a share (HULL_PAD_EDGE):
    // else they stay as a bright seam between the object and its shadow.
    const graphicsMod::glsl::Source COMPOSITE_SHADER("light/CastShadow.composite.frag.glsl");

    gl::Program link(const char* fragment, const char* name)
    {
        return graphicsMod::glProgram::build(VERTEX_SHADER, fragment, "cast shadow shader (vertex)",
                                             std::string("cast shadow shader (") + name + ")",
                                             std::string("cast shadow shader (link ") + name + ")");
    }

    void deleteTargets(Gl& gl)
    {
        for(gl::Framebuffer* fbo :
            {&gl.sharpFbo, &gl.blurAFbo, &gl.blurBFbo, &gl.groundFbo, &gl.buildingSharpFbo, &gl.buildingBlurAFbo,
             &gl.buildingBlurBFbo, &gl.casterHeightFbo, &gl.receivedShadowFbo, &gl.receivedDepthFbo, &gl.heightBlurAFbo,
             &gl.heightBlurBFbo})
            fbo->reset();
        for(gl::Texture* texture :
            {&gl.ground, &gl.frame, &gl.sharp, &gl.blurA, &gl.blurB, &gl.buildingSharp, &gl.buildingBlurA,
             &gl.buildingBlurB, &gl.casterHeight, &gl.receivedShadow, &gl.heightBlurA, &gl.heightBlurB})
            texture->reset();
        gl.casterDepth.reset();
        gl.width = gl.height = 0;
        gl.buildingWidth = gl.buildingHeight = 0;
        gl.receiveWidth = gl.receiveHeight = 0;
    }

    /// The shadow buffer of the buildings in the size of the others (ensureGl). False if it cannot be made (then the
    /// buildings cast into the buffer of the others).
    bool ensureBuildingTargets(Gl& gl)
    {
        if(gl.buildingWidth == gl.width && gl.buildingHeight == gl.height)
            return true;
        GLint prevFbo = 0;
        glGetIntegerv(glFramebuffer::FRAMEBUFFER_BINDING, &prevFbo);
        try
        {
            const int halfW = (gl.width + 1) / 2, halfH = (gl.height + 1) / 2;
            gl.buildingSharp = makeTexture(gl.width, gl.height, GL_LINEAR);
            gl.buildingBlurA = makeTexture(halfW, halfH, GL_LINEAR);
            gl.buildingBlurB = makeTexture(halfW, halfH, GL_LINEAR);
            gl.buildingSharpFbo = makeFramebuffer(gl.fb, gl.buildingSharp.get());
            gl.buildingBlurAFbo = makeFramebuffer(gl.fb, gl.buildingBlurA.get());
            gl.buildingBlurBFbo = makeFramebuffer(gl.fb, gl.buildingBlurB.get());
            gl.buildingWidth = gl.width;
            gl.buildingHeight = gl.height;
        } catch(const std::exception& e)
        {
            LOG.write("Cast shadows: the buildings cast with the blur of the others: %1%\n") % e.what();
            gl.buildingWidth = gl.buildingHeight = 0;
        }
        gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, static_cast<GLuint>(prevFbo));
        glBindTexture(GL_TEXTURE_2D, 0);
        VIDEODRIVER.bindTexture(0);
        return gl.buildingWidth == gl.width && gl.buildingHeight == gl.height;
    }

    void drawFullScreen()
    {
        static const std::array<GLfloat, 8> pos = {-1.f, -1.f, 1.f, -1.f, 1.f, 1.f, -1.f, 1.f};
        static const std::array<GLfloat, 8> uv = {0.f, 0.f, 1.f, 0.f, 1.f, 1.f, 0.f, 1.f};
        glVertexPointer(2, GL_FLOAT, 0, pos.data());
        glTexCoordPointer(2, GL_FLOAT, 0, uv.data());
        glDrawArrays(GL_QUADS, 0, 4);
    }

    /// Screen pixels per pixel of the world (zoom and GUI scale) from the projection
    float worldScale(const GLint* viewport)
    {
        std::array<GLfloat, 16> projection{};
        glGetFloatv(GL_PROJECTION_MATRIX, projection.data());
        const float scale = std::abs(projection[0]) * static_cast<float>(viewport[2]) / 2.f;
        return scale > 0.f ? scale : 1.f;
    }

    /// Blurs the shadow buffer source (full size width x height) into targetB at half size, the blur program and
    /// the half viewport set: horizontally into targetA, then vertically
    void blur(Gl& gl, const GLuint source, const GLuint fboA, const GLuint targetA, const GLuint fboB,
              const float radius, const int width, const int height)
    {
        // The 9 taps reach about 3.5 steps
        const float step = std::max(radius / 3.5f, 1.f);
        gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, fboA);
        glBindTexture(GL_TEXTURE_2D, source);
        glUniform2f(gl.blurStep, step / static_cast<float>(width), 0.f);
        drawFullScreen();
        gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, fboB);
        glBindTexture(GL_TEXTURE_2D, targetA);
        glUniform2f(gl.blurStep, 0.f, step / static_cast<float>(height));
        drawFullScreen();
    }

    /// The shadow buffers blurred in a frame (blurBuffers); the composite reads the sharp one of the others
    struct Softness
    {
        /// The silhouettes of all but the buildings: gl.blurB
        bool shadows;
        /// The silhouettes of the buildings (getBuildingBlurRadius): gl.buildingBlurB
        bool buildings;
        /// The height buffer (getReceiveRamp): gl.heightBlurB
        bool heights;
    };

    /// 2. Blurs the shadow buffers at half resolution (radius in world pixels, scaled to the screen by scale) and
    /// leaves blending and the alpha test off. buildingBuffer: the buildings cast into a buffer of their own, receive:
    /// the height buffer is drawn.
    Softness blurBuffers(Gl& gl, const GLint* viewport, const Params& p, const float scale, const bool buildingBuffer,
                         const bool receive, const bool scissor)
    {
        const int width = viewport[2], height = viewport[3];
        Softness soft{};
        const float radius = getObjectBlurRadius(p) * scale;
        soft.shadows = radius >= 1.f;
        const float buildingRadius = getBuildingBlurRadius() * scale;
        soft.buildings = buildingBuffer && buildingRadius >= 1.f;
        // The casters over the objects as soft as their shadows on the ground
        const float heightRadius = std::max(soft.shadows ? radius : 0.f, soft.buildings ? buildingRadius : 0.f);
        soft.heights = receive && heightRadius >= 1.f;
        glDisable(GL_BLEND);
        glDisable(GL_ALPHA_TEST);
        if(soft.shadows || soft.buildings || soft.heights)
        {
            glDisable(GL_SCISSOR_TEST);
            glViewport(0, 0, (width + 1) / 2, (height + 1) / 2);
            glUseProgram(gl.blurProgram.get());
            glUniform1i(gl.blurTex, 0);
            if(soft.shadows)
                blur(gl, gl.sharp.get(), gl.blurAFbo.get(), gl.blurA.get(), gl.blurBFbo.get(), radius, width, height);
            if(soft.buildings)
                blur(gl, gl.buildingSharp.get(), gl.buildingBlurAFbo.get(), gl.buildingBlurA.get(),
                     gl.buildingBlurBFbo.get(), buildingRadius, width, height);
            if(soft.heights)
                blur(gl, gl.casterHeight.get(), gl.heightBlurAFbo.get(), gl.heightBlurA.get(), gl.heightBlurBFbo.get(),
                     heightRadius, width, height);
            glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
            if(scissor)
                glEnable(GL_SCISSOR_TEST);
        }
        return soft;
    }

    /// 3. The frame as it is now (width x height, the framebuffer of the frame bound), 4. the shadows onto the pixels
    /// that are still ground
    void drawComposite(const Gl& gl, const int width, const int height, const Softness& soft, const bool buildingBuffer,
                       const bool receive)
    {
        glBindTexture(GL_TEXTURE_2D, gl.frame.get());
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, width, height);
        glUseProgram(gl.compositeProgram.get());
        glUniform1i(gl.compFrame, 0);
        glUniform1i(gl.compGround, 1);
        glUniform1i(gl.compSharp, 2);
        glUniform1i(gl.compSoft, 3);
        glUniform1f(gl.compSoftOn, soft.shadows ? 1.f : 0.f);
        glUniform2f(gl.compTexel, 1.f / static_cast<float>(width), 1.f / static_cast<float>(height));
        glUniform1f(gl.compPadEdge, HULL_PAD_EDGE);
        glUniform1f(gl.compBuildingOn, buildingBuffer ? 1.f : 0.f);
        glUniform1i(gl.compBuildingSharp, 4);
        glUniform1i(gl.compBuildingSoft, 5);
        glUniform1f(gl.compBuildingFootSoft, getBuildingFootSoftness());
        glUniform1f(gl.compObjectFootSoft, getObjectFootSoftness());
        glUniform1f(gl.compReceivedOn, receive ? 1.f : 0.f);
        glUniform1i(gl.compReceived, 6);
        if(receive)
        {
            glActiveTexture(GL_TEXTURE6);
            glBindTexture(GL_TEXTURE_2D, gl.receivedShadow.get());
        }
        if(buildingBuffer)
        {
            glActiveTexture(GL_TEXTURE4);
            glBindTexture(GL_TEXTURE_2D, gl.buildingSharp.get());
            glActiveTexture(GL_TEXTURE5);
            glBindTexture(GL_TEXTURE_2D, soft.buildings ? gl.buildingBlurB.get() : gl.buildingSharp.get());
        }
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, gl.ground.get());
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, gl.sharp.get());
        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D, soft.shadows ? gl.blurB.get() : gl.sharp.get());
        glActiveTexture(GL_TEXTURE0);
        drawFullScreen();
        glUseProgram(0);
        for(const GLenum unit :
            {GL_TEXTURE6, GL_TEXTURE5, GL_TEXTURE4, GL_TEXTURE3, GL_TEXTURE2, GL_TEXTURE1, GL_TEXTURE0})
        {
            glActiveTexture(unit);
            glBindTexture(GL_TEXTURE_2D, 0);
        }
        VIDEODRIVER.bindTexture(0);
    }
} // namespace

gl::Texture makeTexture(int width, int height, GLint filter)
{
    gl::Texture tex;
    tex.create();
    glBindTexture(GL_TEXTURE_2D, tex.get());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    return tex;
}

gl::Framebuffer makeFramebuffer(const glFramebuffer::Functions& fb, GLuint texture)
{
    gl::Framebuffer fbo;
    fbo.create(fb);
    fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, fbo.get());
    fb.framebufferTexture2D(glFramebuffer::FRAMEBUFFER, glFramebuffer::COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    if(!fb.isComplete("cast shadow"))
        throw std::runtime_error("cast shadow: framebuffer incomplete");
    return fbo;
}

bool ensureGl(Gl& gl, const int width, const int height)
{
    if(reg::isFailed(reg::Key::cast_shadow))
        return false;
    try
    {
        if(!gl.tried)
        {
            gl.tried = true;
            graphicsMod::fallback::require(glCreateShader && glUseProgram && glBlendEquation && glActiveTexture
                                             && glGetPointerv,
                                           "OpenGL 2.0 functions are missing");
            graphicsMod::fallback::require(gl.fb.load(graphicsMod::glContext::getProcLoader()),
                                           "no framebuffer objects");
            gl.blurProgram = link(BLUR_SHADER, "blur");
            gl.blurTex = glGetUniformLocation(gl.blurProgram.get(), "uTex");
            gl.blurStep = glGetUniformLocation(gl.blurProgram.get(), "uStep");
            gl.compositeProgram = link(COMPOSITE_SHADER, "composite");
            gl.compFrame = glGetUniformLocation(gl.compositeProgram.get(), "uFrame");
            gl.compGround = glGetUniformLocation(gl.compositeProgram.get(), "uGround");
            gl.compSharp = glGetUniformLocation(gl.compositeProgram.get(), "uSharp");
            gl.compSoft = glGetUniformLocation(gl.compositeProgram.get(), "uSoft");
            gl.compSoftOn = glGetUniformLocation(gl.compositeProgram.get(), "uSoftOn");
            gl.compTexel = glGetUniformLocation(gl.compositeProgram.get(), "uTexel");
            gl.compPadEdge = glGetUniformLocation(gl.compositeProgram.get(), "uPadEdge");
            gl.compBuildingOn = glGetUniformLocation(gl.compositeProgram.get(), "uBuildingOn");
            gl.compBuildingSharp = glGetUniformLocation(gl.compositeProgram.get(), "uBuildingSharp");
            gl.compBuildingSoft = glGetUniformLocation(gl.compositeProgram.get(), "uBuildingSoft");
            gl.compBuildingFootSoft = glGetUniformLocation(gl.compositeProgram.get(), "uBuildingFootSoft");
            gl.compObjectFootSoft = glGetUniformLocation(gl.compositeProgram.get(), "uObjectFootSoft");
            gl.compReceivedOn = glGetUniformLocation(gl.compositeProgram.get(), "uReceivedOn");
            gl.compReceived = glGetUniformLocation(gl.compositeProgram.get(), "uReceived");
        }
        if(gl.width != width || gl.height != height)
        {
            GLint prevFbo = 0;
            glGetIntegerv(glFramebuffer::FRAMEBUFFER_BINDING, &prevFbo);
            deleteTargets(gl);
            const int halfW = (width + 1) / 2, halfH = (height + 1) / 2;
            gl.ground = makeTexture(width, height, GL_NEAREST);
            gl.frame = makeTexture(width, height, GL_NEAREST);
            gl.sharp = makeTexture(width, height, GL_LINEAR);
            gl.blurA = makeTexture(halfW, halfH, GL_LINEAR);
            gl.blurB = makeTexture(halfW, halfH, GL_LINEAR);
            gl.sharpFbo = makeFramebuffer(gl.fb, gl.sharp.get());
            gl.blurAFbo = makeFramebuffer(gl.fb, gl.blurA.get());
            gl.blurBFbo = makeFramebuffer(gl.fb, gl.blurB.get());
            gl.groundFbo = makeFramebuffer(gl.fb, gl.ground.get());
            gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, static_cast<GLuint>(prevFbo));
            glBindTexture(GL_TEXTURE_2D, 0);
            VIDEODRIVER.bindTexture(0);
            gl.width = width;
            gl.height = height;
        }
        return true;
    } catch(const std::exception& e)
    {
        reg::fail(reg::Key::cast_shadow, e.what());
        LOG.write("Cast shadows are not available, drawing the shadows of the original: %1%\n") % e.what();
        return false;
    }
}

void clearBuffer(const GLbitfield mask)
{
    const bool scissor = glIsEnabled(GL_SCISSOR_TEST) == GL_TRUE;
    glDisable(GL_SCISSOR_TEST);
    std::array<GLfloat, 4> clearColor{};
    glGetFloatv(GL_COLOR_CLEAR_VALUE, clearColor.data());
    glClearColor(0.f, 0.f, 0.f, 0.f);
    glClear(mask);
    glClearColor(clearColor[0], clearColor[1], clearColor[2], clearColor[3]);
    if(scissor)
        glEnable(GL_SCISSOR_TEST);
}

void renderShadows(State& s, const GLint* viewport)
{
    Gl& gl = s.gl;
    Params p = getParams();
    p.strength *= s.farKeep;
    GLint prevFbo = 0;
    glGetIntegerv(glFramebuffer::FRAMEBUFFER_BINDING, &prevFbo);
    const bool scissor = glIsEnabled(GL_SCISSOR_TEST) == GL_TRUE;
    const bool cull = glIsEnabled(GL_CULL_FACE) == GL_TRUE;
    glDisable(GL_CULL_FACE);

    // 1. Silhouettes into the shadow buffer: r = darkness, g = darkness * relative height, maximum of all
    std::optional<frameProfile::Scope> step(std::in_place, frameProfile::ShadowBuild);
    std::vector<Run> runs;
    buildVertices(s, p, runs);
    step.reset();
    step.emplace(frameProfile::ShadowSharp);
    // The buildings into a buffer of their own if they have a blur of their own (their runs come last)
    const bool buildingBuffer = !runs.empty() && runs.back().ownBuffer && ensureBuildingTargets(gl);
    drawSilhouettes(s, runs, buildingBuffer, scissor);
    // The silhouettes into the height buffer as well (the objects take on the shadows of the others)
    const bool receive = s.receiving && ensureReceive(gl);
    step.reset();
    step.emplace(frameProfile::ShadowHeights);
    if(receive)
        drawHeights(s, runs);
    step.reset();
    step.emplace(frameProfile::ShadowBlur);

    const float scale = worldScale(viewport);
    const Softness soft = blurBuffers(gl, viewport, p, scale, buildingBuffer, receive, scissor);
    // The shadow of the others on the visible pixels of the objects
    step.reset();
    step.emplace(frameProfile::ShadowReceived);
    if(receive)
        drawReceived(s, p, soft.heights ? gl.heightBlurB.get() : gl.casterHeight.get(), scale);
    step.reset();
    step.emplace(frameProfile::ShadowComposite);

    // (after the received shadow: the objects keep it under the cover of the leaning trees)
    drawCover(s);
    gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, static_cast<GLuint>(prevFbo));
    drawComposite(gl, viewport[2], viewport[3], soft, buildingBuffer, receive);
    glEnable(GL_ALPHA_TEST);
    glEnable(GL_BLEND);
    if(cull)
        glEnable(GL_CULL_FACE);
}
} // namespace graphicsMod::castShadow::detail
