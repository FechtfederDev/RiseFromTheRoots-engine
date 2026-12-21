// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/WaterReflection.h"
#include "graphicsMod/GBuffer.h"
#include "graphicsMod/GameTime.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/WaterSurface.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

namespace graphicsMod::waterReflection {

namespace {
    struct Gl
    {
        bool tried = false;
        gl::Program program;
        gl::Texture image;
        int imageWidth = 0, imageHeight = 0;
        GLint gbufferInvSize = -1, imageSize = -1, margin = -1, screenPerWorld = -1, worldCenter = -1, time = -1,
              strength = -1, mapHeight = -1, figures = -1, terrainMin = -1, terrainFull = -1;
    };

    struct State
    {
        bool shown = false;
        std::string error;
        Gl gl;
    };

    void releaseGl(bool /*contextCurrent*/);

    State& state()
    {
        static State s;
        static const bool registered = (glContext::addReleaser(releaseGl), true);
        (void)registered;
        return s;
    }

    void releaseGl(bool /*contextCurrent*/)
    {
        State& s = state();
        s.gl = Gl();
    }

    const graphicsMod::glsl::Source VERTEX_SHADER("water/WaterReflection.vert.glsl");

    // Screen space reflection in the G-buffer
    const graphicsMod::glsl::Source FRAGMENT_SHADER("water/WaterReflection.frag.glsl");

    gl::Program link()
    {
        return glProgram::build(VERTEX_SHADER, FRAGMENT_SHADER, "water reflection shader", "water reflection shader",
                                "water reflection program");
    }

    /// Sets the program up on first use; false if it is not available
    bool ensureProgram(State& s)
    {
        if(s.gl.tried)
            return s.gl.program.isValid();
        s.gl.tried = true;
        try
        {
            fallback::require(glCreateShader && glUseProgram && glActiveTexture, "OpenGL 2.0 functions are missing");
            s.gl.program = link();
        } catch(const std::exception& e)
        {
            reg::fail(reg::Key::water_reflection, e.what());
            s.error = e.what();
            LOG.write("Water reflections are not available: %1%\n") % s.error;
            return false;
        }
        glUseProgram(s.gl.program.get());
        glUniform1i(glGetUniformLocation(s.gl.program.get(), "image"), 0);
        glUniform1i(glGetUniformLocation(s.gl.program.get(), "gbuffer"), 1);
        glUniform1i(glGetUniformLocation(s.gl.program.get(), "mask"), 2);
        s.gl.gbufferInvSize = glGetUniformLocation(s.gl.program.get(), "gbufferInvSize");
        s.gl.imageSize = glGetUniformLocation(s.gl.program.get(), "imageSize");
        s.gl.margin = glGetUniformLocation(s.gl.program.get(), "margin");
        s.gl.screenPerWorld = glGetUniformLocation(s.gl.program.get(), "screenPerWorld");
        s.gl.worldCenter = glGetUniformLocation(s.gl.program.get(), "worldCenter");
        s.gl.time = glGetUniformLocation(s.gl.program.get(), "time");
        s.gl.strength = glGetUniformLocation(s.gl.program.get(), "strength");
        s.gl.mapHeight = glGetUniformLocation(s.gl.program.get(), "mapHeight");
        s.gl.figures = glGetUniformLocation(s.gl.program.get(), "figures");
        s.gl.terrainMin = glGetUniformLocation(s.gl.program.get(), "terrainMin");
        s.gl.terrainFull = glGetUniformLocation(s.gl.program.get(), "terrainFull");
        glUseProgram(0);
        return true;
    }

    /// Copies the world drawn so far (bound framebuffer, viewport at 0, 0) into the image texture
    void copyImage(Gl& gl, unsigned width, unsigned height)
    {
        const auto w = static_cast<int>(width), h = static_cast<int>(height);
        if(!gl.image.isValid())
            gl.image.create();
        glBindTexture(GL_TEXTURE_2D, gl.image.get());
        if(gl.imageWidth != w || gl.imageHeight != h)
        {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            gl.imageWidth = w;
            gl.imageHeight = h;
        }
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
    }
} // namespace

static_assert(static_cast<int>(MAX_LEVEL) == reg::entry(reg::Key::water_reflection).maxValue);
void setLevel(unsigned level)
{
    reg::set(reg::Key::water_reflection, static_cast<int>(std::min(level, MAX_LEVEL)));
}

unsigned getLevel()
{
    return static_cast<unsigned>(reg::value(reg::Key::water_reflection));
}

float getZoomFade(float screenPerWorld, unsigned level)
{
    const float full = level >= 2 ? FADE_FULL_WIDE : FADE_FULL;
    const float gone = level >= 2 ? FADE_GONE_WIDE : FADE_GONE;
    const float t = std::clamp((screenPerWorld - gone) / (full - gone), 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

bool beginFrame(const frame::FrameContext& context, const float screenPerWorld)
{
    State& s = state();
    s.shown = false;
    // (the reflections lie on the new water only: the original water stays as it was)
    return getLevel() > 0 && !reg::isFailed(reg::Key::water_reflection) && waterSurface::isShown(context)
           && gbuffer::isAvailable() && getZoomFade(screenPerWorld, getLevel()) > 0.f;
}

void apply(unsigned maskTexture, unsigned width, unsigned height, const PointF& worldCenter, unsigned mapHeight,
           const float keep)
{
    State& s = state();
    s.shown = false;
    if(!getLevel() || reg::isFailed(reg::Key::water_reflection) || !maskTexture || !width || !height || !mapHeight)
        return;
    gbuffer::Target target{};
    if(!gbuffer::getTarget(target) || !ensureProgram(s))
        return;
    const float strength = STRENGTH * getZoomFade(target.screenPerWorld, getLevel()) * keep;
    if(strength <= 0.f)
        return;
    glPushAttrib(GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT | GL_VIEWPORT_BIT);
    glViewport(0, 0, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
    glActiveTexture(GL_TEXTURE0);
    copyImage(s.gl, width, height);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_BLEND);
    glUseProgram(s.gl.program.get());
    glUniform2f(s.gl.gbufferInvSize, 1.f / static_cast<float>(target.width), 1.f / static_cast<float>(target.height));
    glUniform2f(s.gl.imageSize, static_cast<float>(width), static_cast<float>(height));
    glUniform1f(s.gl.margin, static_cast<float>(target.margin));
    glUniform1f(s.gl.screenPerWorld, target.screenPerWorld);
    glUniform2f(s.gl.worldCenter, worldCenter.x, worldCenter.y);
    glUniform1f(s.gl.time, static_cast<float>(std::fmod(gameTime::getSeconds(), 3600.)));
    glUniform1f(s.gl.strength, strength);
    glUniform1f(s.gl.mapHeight, static_cast<float>(mapHeight));
    const bool wide = getLevel() >= 2;
    glUniform1f(s.gl.figures, wide ? 1.f : 0.f);
    glUniform1f(s.gl.terrainMin, wide ? TERRAIN_MIN_WIDE : TERRAIN_MIN);
    glUniform1f(s.gl.terrainFull, wide ? TERRAIN_FULL_WIDE : TERRAIN_FULL);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, maskTexture);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, target.texture);
    glActiveTexture(GL_TEXTURE0);
    glBegin(GL_QUADS);
    glVertex2f(-1.f, -1.f);
    glVertex2f(1.f, -1.f);
    glVertex2f(1.f, 1.f);
    glVertex2f(-1.f, 1.f);
    glEnd();
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
    glPopAttrib();
    s.shown = true;
}

const char* getError()
{
    return state().error.c_str();
}

bool wasShown()
{
    return state().shown;
}

} // namespace graphicsMod::waterReflection
