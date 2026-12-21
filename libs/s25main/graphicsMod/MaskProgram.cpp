// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/MaskProgram.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "s25util/Log.h"
#include <cmath>
#include <stdexcept>
#include <string>

namespace graphicsMod::maskProgram {
namespace {
    // Fixed function transform, y of the vertex in the drawing space of the sprites
    const graphicsMod::glsl::Source VERTEX_SHADER("frame/MaskProgram.vert.glsl");

    // All sprite draws of the mask pass, the mode selects the output
    const graphicsMod::glsl::Source FRAGMENT_SHADER("frame/MaskProgram.frag.glsl");

    enum Uniform
    {
        U_LIGHT_SCALE,
        U_STEPS,
        U_FULL,
        NUM_UNIFORMS
    };
    constexpr std::array<const char*, NUM_UNIFORMS> UNIFORM_NAMES = {"lightScale", "steps", "full"};

    struct State
    {
        bool tried = false;
        gl::Program program;
        std::array<GLint, NUM_UNIFORMS> location{};
        /// Values set last (the program keeps them): a uniform is set again only when it changes
        std::array<std::array<GLfloat, 4>, NUM_UNIFORMS> value{};
        std::array<bool, NUM_UNIFORMS> known{};
        /// Attributes set last without arrays (glVertexAttrib), valid only if known
        DrawAttribute draw{};
        LightAttribute light{};
        bool drawKnown = false, lightKnown = false;
    };
    State& state()
    {
        static State s;
        return s;
    }

    void release(bool /*contextCurrent*/)
    {
        State& s = state();
        s = State();
    }

    /// Name of the mask pass in the fallback (it has no switch of its own)
    constexpr const char* FALLBACK_NAME = "mask_pass";

    /// Sets uniform u to the n values of v if they differ from the last ones
    void set(State& s, Uniform u, const GLfloat* v, unsigned n)
    {
        std::array<GLfloat, 4>& last = s.value[u];
        bool same = s.known[u];
        for(unsigned i = 0; i < n && same; i++)
            same = last[i] == v[i];
        if(same)
            return;
        for(unsigned i = 0; i < n; i++)
            last[i] = v[i];
        s.known[u] = true;
        const GLint loc = s.location[u];
        if(n == 1)
            glUniform1f(loc, v[0]);
        else if(n == 2)
            glUniform2f(loc, v[0], v[1]);
        else if(n == 3)
            glUniform3f(loc, v[0], v[1], v[2]);
        else
            glUniform4f(loc, v[0], v[1], v[2], v[3]);
    }
} // namespace

GLuint get()
{
    State& s = state();
    if(s.tried || fallback::isFailed(FALLBACK_NAME))
        return s.program.get();
    s.tried = true;
    // It belongs to a GL context: a new one creates it again
    static const bool registered = (glContext::addReleaser(release), true);
    (void)registered;
    if(!glCreateShader || !glCreateProgram || !glUseProgram || !glActiveTexture || !glBlendEquation
       || !glBindAttribLocation || !glVertexAttrib3fv)
    {
        fallback::fail(FALLBACK_NAME, "no GLSL");
        LOG.write("Mask pass: no GLSL, sprites are masked with the fixed function\n");
        return 0;
    }
    try
    {
        s.program = glProgram::build(VERTEX_SHADER, FRAGMENT_SHADER, "mask shader (vertex)", "mask shader (fragment)",
                                     "link", [](GLuint program) {
                                         glBindAttribLocation(program, DRAW_ATTRIBUTE, "drawValues");
                                         glBindAttribLocation(program, LIGHT_ATTRIBUTE, "lightValues");
                                     });
    } catch(const std::exception& e)
    {
        fallback::fail(FALLBACK_NAME, e.what());
        LOG.write("Mask pass: no GLSL program (%1%), sprites are masked with the fixed function\n") % e.what();
        return 0;
    }
    GLint current = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &current);
    glUseProgram(s.program.get());
    glUniform1i(glGetUniformLocation(s.program.get(), "tex"), 0);
    glUniform1i(glGetUniformLocation(s.program.get(), "light"), 1);
    // Asked once: a query per draw waits for the GL thread of the driver
    for(unsigned i = 0; i < NUM_UNIFORMS; i++)
        s.location[i] = glGetUniformLocation(s.program.get(), UNIFORM_NAMES[i]);
    glUseProgram(static_cast<GLuint>(current));
    return s.program.get();
}

DrawAttribute drawAttribute(const Values& v)
{
    GLfloat value = 0.f;
    switch(v.mode)
    {
        case Mode::Flat:
        {
            const auto code = [&v](unsigned i) { return roundHalfAway(v.color[i] * 255.f); };
            value = static_cast<GLfloat>(code(0) * 65536 + code(1) * 256 + code(2));
            break;
        }
        case Mode::SoftShadow: value = v.strength; break;
        case Mode::Light:
        case Mode::Sun: value = static_cast<GLfloat>(roundHalfAway(v.layer * 255.f)); break;
    }
    return {static_cast<GLfloat>(v.mode), v.minAlpha, value};
}

LightAttribute lightAttribute(const Values& v)
{
    if(v.mode == Mode::Light)
        return {v.slope[0], v.slope[1], 0.f};
    if(v.mode == Mode::Sun)
        return {v.foot, v.shadow[0], v.shadow[1]};
    return {};
}

void setUniforms(const Values& v)
{
    State& s = state();
    if(v.mode == Mode::Light || v.mode == Mode::Sun)
        set(s, U_LIGHT_SCALE, v.lightScale.data(), 2);
    if(v.mode == Mode::Sun)
    {
        set(s, U_STEPS, &v.steps, 1);
        set(s, U_FULL, v.full.data(), 2);
    }
}

void setAttributes(const Values& v)
{
    State& s = state();
    const DrawAttribute draw = drawAttribute(v);
    if(!s.drawKnown || s.draw != draw)
    {
        glVertexAttrib3fv(DRAW_ATTRIBUTE, draw.data());
        s.draw = draw;
        s.drawKnown = true;
    }
    if(v.mode != Mode::Light && v.mode != Mode::Sun)
        return;
    const LightAttribute light = lightAttribute(v);
    if(!s.lightKnown || s.light != light)
    {
        glVertexAttrib3fv(LIGHT_ATTRIBUTE, light.data());
        s.light = light;
        s.lightKnown = true;
    }
}

void forgetAttributes()
{
    State& s = state();
    s.drawKnown = s.lightKnown = false;
}

} // namespace graphicsMod::maskProgram
