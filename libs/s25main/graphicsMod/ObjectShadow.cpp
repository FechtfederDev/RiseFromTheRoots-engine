// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/ObjectShadow.h"
#include "CaptureMask.h"
#include "graphicsMod/GBuffer.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/frame/FrameContext.h"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

namespace graphicsMod::objectShadow {

namespace {
    struct Gl
    {
        bool tried = false;
        gl::Program program;
        GLint gbufferInvSize = -1, maskInvSize = -1, margin = -1, ray = -1, strength = -1;
    };

    struct State
    {
        std::string error;
        Stats stats;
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

    const graphicsMod::glsl::Source VERTEX_SHADER("light/ObjectShadow.vert.glsl");

    // Ray marching in the G-buffer, upscaler/gbuffer.raymarch
    const graphicsMod::glsl::Source FRAGMENT_SHADER("light/ObjectShadow.frag.glsl");

    gl::Program link()
    {
        return glProgram::build(VERTEX_SHADER, FRAGMENT_SHADER, "object shadow shader", "object shadow shader",
                                "object shadow program");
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
            reg::fail(reg::Key::object_shadow, e.what());
            s.error = e.what();
            LOG.write("Object shadows are not available: %1%\n") % s.error;
            return false;
        }
        glUseProgram(s.gl.program.get());
        glUniform1i(glGetUniformLocation(s.gl.program.get(), "gbuffer"), 0);
        glUniform1i(glGetUniformLocation(s.gl.program.get(), "mask"), 1);
        s.gl.gbufferInvSize = glGetUniformLocation(s.gl.program.get(), "gbufferInvSize");
        s.gl.maskInvSize = glGetUniformLocation(s.gl.program.get(), "maskInvSize");
        s.gl.margin = glGetUniformLocation(s.gl.program.get(), "margin");
        s.gl.ray = glGetUniformLocation(s.gl.program.get(), "ray");
        s.gl.strength = glGetUniformLocation(s.gl.program.get(), "strength");
        glUseProgram(0);
        return true;
    }
} // namespace

static_assert(static_cast<int>(MAX_LEVEL) == reg::entry(reg::Key::object_shadow).maxValue);
void setLevel(unsigned level)
{
    reg::set(reg::Key::object_shadow, static_cast<int>(std::min(level, MAX_LEVEL)));
}

unsigned getLevel()
{
    return static_cast<unsigned>(reg::value(reg::Key::object_shadow));
}

float getStrength(unsigned level)
{
    constexpr float strengths[MAX_LEVEL + 1] = {0.f, 0.25f, 0.4f, 0.55f};
    return strengths[std::min(level, MAX_LEVEL)];
}

bool isWanted()
{
    return getLevel() > 0 && !reg::isFailed(reg::Key::object_shadow) && gbuffer::isAvailable();
}

Point<int> stepOffset(unsigned k, float screenPerWorld)
{
    const float t = T_MAX * static_cast<float>(k) / static_cast<float>(STEPS);
    const frame::Sun sun = frame::getSun();
    const float dx = -sun.x * screenPerWorld * t;
    const float dy = -(1.f - sun.y) * screenPerWorld * t;
    return Point<int>(static_cast<int>(std::floor(dx + 0.5f)), static_cast<int>(std::floor(dy + 0.5f)));
}

float occlusion(float casterHeight, float rayHeight, float t)
{
    const float w = SOFT + SOFT_T * t;
    const float above = std::clamp((casterHeight - rayHeight) / w + 0.5f, 0.f, 1.f);
    const float thick = std::clamp((rayHeight - (casterHeight - THICKNESS)) / w + 0.5f, 0.f, 1.f);
    return above * thick;
}

void apply(unsigned maskTexture, unsigned width, unsigned height, const float keep)
{
    State& s = state();
    s.stats = Stats();
    if(!getLevel() || reg::isFailed(reg::Key::object_shadow) || !maskTexture || !width || !height)
        return;
    gbuffer::Target target{};
    if(!gbuffer::getTarget(target) || !ensureProgram(s))
        return;
    glPushAttrib(GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT | GL_VIEWPORT_BIT);
    glViewport(0, 0, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_BLEND);
    // Destination times the factor of the shader
    glBlendFunc(GL_DST_COLOR, GL_ZERO);
    glUseProgram(s.gl.program.get());
    glUniform2f(s.gl.gbufferInvSize, 1.f / static_cast<float>(target.width), 1.f / static_cast<float>(target.height));
    glUniform2f(s.gl.maskInvSize, 1.f / static_cast<float>(width), 1.f / static_cast<float>(height));
    glUniform1f(s.gl.margin, static_cast<float>(target.margin));
    const frame::Sun sun = frame::getSun();
    glUniform2f(s.gl.ray, -sun.x * target.screenPerWorld, -(1.f - sun.y) * target.screenPerWorld);
    const float strength = getStrength(getLevel()) * keep;
    glUniform1f(s.gl.strength, strength);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, maskTexture);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, target.texture);
    glBegin(GL_QUADS);
    glVertex2f(-1.f, -1.f);
    glVertex2f(1.f, -1.f);
    glVertex2f(1.f, 1.f);
    glVertex2f(-1.f, 1.f);
    glEnd();
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
    glPopAttrib();
    s.stats.shown = true;
    s.stats.strength = strength;
    s.stats.margin = target.margin;
}

const char* getError()
{
    return state().error.c_str();
}

Stats getStats()
{
    return state().stats;
}

} // namespace graphicsMod::objectShadow
