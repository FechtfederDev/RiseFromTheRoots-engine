// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/lavaglow/LavaGlow.h"
#include "graphicsMod/GameTime.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/TerrainLavaGround.h"
#include "graphicsMod/core/DevConfig.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/frame/FrameContext.h"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <stdexcept>

namespace graphicsMod::lavaGlow {

namespace {
    constexpr double TAU = 6.283185307179586;

    struct Gl
    {
        bool tried = false;
        gl::Program program;
        GLint field = -1, worldCenter = -1, screenCenter = -1, worldPerScreen = -1, fieldMap = -1, mapInvSize = -1,
              cells = -1, glow = -1, time = -1, groundScale = -1, maxReach = -1, tint = -1;
    };
    struct Field
    {
        unsigned width = 0, height = 0;
        std::vector<uint8_t> data;
        bool dirty = false;
        gl::Texture texture;
    };

    void releaseGl(bool /*contextCurrent*/);

    Gl& gl()
    {
        static Gl g;
        static const bool registered = (glContext::addReleaser(releaseGl), true);
        (void)registered;
        return g;
    }

    Field& field()
    {
        static Field f;
        return f;
    }

    void releaseGl(bool /*contextCurrent*/)
    {
        gl() = Gl();
        Field& f = field();
        f.texture.reset();
        f.dirty = !f.data.empty();
    }

    const graphicsMod::glsl::Source VERTEX_SHADER("light/ObjectShadow.vert.glsl");
    const graphicsMod::glsl::Source FRAGMENT_SHADER("lavaglow/LavaGlow.frag.glsl");

    bool ensureProgram(Gl& g)
    {
        if(g.tried)
            return g.program.isValid();
        g.tried = true;
        try
        {
            fallback::require(glCreateShader && glUseProgram, "OpenGL 2.0 functions are missing");
            g.program = glProgram::build(VERTEX_SHADER, FRAGMENT_SHADER, "lava glow shader", "lava glow shader",
                                         "lava glow program");
        } catch(const std::exception& e)
        {
            reg::fail(reg::Key::lava_glow, e.what());
            LOG.write("The glow of the lava is not available: %1%\n") % e.what();
            return false;
        }
        const GLuint program = g.program.get();
        const auto loc = [&](const char* name) { return glGetUniformLocation(program, name); };
        g.field = loc("field");
        g.worldCenter = loc("worldCenter");
        g.screenCenter = loc("screenCenter");
        g.worldPerScreen = loc("worldPerScreen");
        g.fieldMap = loc("fieldMap");
        g.mapInvSize = loc("mapInvSize");
        g.cells = loc("cells");
        g.glow = loc("glow");
        g.time = loc("time");
        g.groundScale = loc("groundScale");
        g.maxReach = loc("maxReach");
        g.tint = loc("tint");
        return true;
    }

    gl::Texture createTexture(const Field& f)
    {
        gl::Texture texture;
        texture.create();
        glBindTexture(GL_TEXTURE_2D, texture.get());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE8, static_cast<GLsizei>(f.width), static_cast<GLsizei>(f.height), 0,
                     GL_LUMINANCE, GL_UNSIGNED_BYTE, f.data.data());
        return texture;
    }

    double getRealSeconds()
    {
        using Clock = std::chrono::steady_clock;
        static const Clock::time_point start = Clock::now();
        return std::chrono::duration<double>(Clock::now() - start).count();
    }

    double getSeconds() { return devConfig::isReproducible() ? gameTime::getSeconds() : getRealSeconds(); }

    float getTurns(double seconds, double periodSec)
    {
        const double turns = seconds / periodSec;
        return static_cast<float>(turns - std::floor(turns));
    }
} // namespace

Params getParams()
{
    return {static_cast<float>(reg::value(reg::Key::lava_glow_reach_nodes)),
            static_cast<float>(reg::value(reg::Key::lava_glow_strength_percent)) / 100.f,
            static_cast<float>(reg::value(reg::Key::lava_glow_flicker_percent)) / 100.f,
            static_cast<float>(reg::value(reg::Key::lava_glow_period_s))};
}

float getGlow(float distanceNodes, float reachNodes)
{
    if(reachNodes <= 0.f)
        return 0.f;
    const float nearness = std::clamp(1.f - distanceNodes / reachNodes, 0.f, 1.f);
    return nearness * nearness;
}

float getFlicker(double seconds, float phase, float depth, float periodSec)
{
    const double a = 0.5 + 0.5 * std::sin(TAU * (getTurns(seconds, periodSec) + phase));
    const float turnsSecond = getTurns(seconds, periodSec * SECOND_SWING_PERIODS);
    const double b =
      0.5 + 0.5 * std::sin(TAU * (turnsSecond + SECOND_SWING_PHASE_SCALE * phase + SECOND_SWING_PHASE_OFFSET));
    const double level = FIRST_SWING_WEIGHT * a + SECOND_SWING_WEIGHT * b;
    return static_cast<float>(1.0 - depth * (1.0 - level));
}

float getPeakGain(const Params& params)
{
    return params.strength * MAX_GLOW;
}

float getDistanceOfByte(uint8_t value)
{
    return (1.f - static_cast<float>(value) / 255.f) * MAX_REACH_NODES;
}

void setField(unsigned width, unsigned height, std::vector<uint8_t> data)
{
    Field& f = field();
    f.width = width;
    f.height = height;
    f.data = std::move(data);
    f.dirty = true;
}

bool isWanted()
{
    return reg::value(reg::Key::lava_glow) != 0 && !reg::isFailed(reg::Key::lava_glow) && !field().data.empty();
}

void apply(const frame::WorldOnScreen& view, unsigned width, unsigned height)
{
    if(!isWanted() || !width || !height || view.mapSize.x <= 0.f || view.mapSize.y <= 0.f || view.screenPerWorld <= 0.f)
        return;
    Gl& g = gl();
    if(!ensureProgram(g))
        return;
    Field& f = field();
    if(f.dirty || !f.texture.isValid())
    {
        GLint prev = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
        f.texture = createTexture(f);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prev));
        f.dirty = false;
    }
    const Params p = getParams();
    const double seconds = getSeconds();
    GLint active = GL_TEXTURE0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    glActiveTexture(GL_TEXTURE0);
    GLint prevTexture = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTexture);
    glBindTexture(GL_TEXTURE_2D, f.texture.get());
    glPushAttrib(GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT | GL_VIEWPORT_BIT);
    glViewport(0, 0, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_BLEND);
    // The light lifts the colour of what is drawn: dst * (1 + src), so dark and bright pixels keep their relations
    glBlendFunc(GL_DST_COLOR, GL_ONE);
    glUseProgram(g.program.get());
    glUniform1i(g.field, 0);
    glUniform2f(g.worldCenter, view.worldCenter.x, view.worldCenter.y);
    glUniform2f(g.screenCenter, view.screenCenter.x, view.screenCenter.y);
    glUniform1f(g.worldPerScreen, 1.f / view.screenPerWorld);
    glUniform4f(g.fieldMap, 1.f / frame::NODE_DX, 1.f / (terrainLavaGround::NODE_DY * frame::GROUND_Y_SCALE),
                1.f / static_cast<float>(f.width), 1.f / static_cast<float>(f.height));
    glUniform2f(g.mapInvSize, 1.f / view.mapSize.x, 1.f / view.mapSize.y);
    glUniform2f(g.cells, static_cast<float>(frame::getPatternCells(view.mapSize.x, PHASE_CELL_PX)),
                static_cast<float>(frame::getPatternCells(view.mapSize.y * frame::GROUND_Y_SCALE, PHASE_CELL_PX)));
    glUniform3f(g.glow, p.reachNodes, getPeakGain(p), p.flickerDepth);
    glUniform3f(g.tint, TINT[0], TINT[1], TINT[2]);
    glUniform2f(g.time, getTurns(seconds, p.flickerPeriodSec),
                getTurns(seconds, static_cast<double>(p.flickerPeriodSec) * SECOND_SWING_PERIODS));
    glUniform1f(g.groundScale, frame::GROUND_Y_SCALE);
    glUniform1f(g.maxReach, MAX_REACH_NODES);
    glBegin(GL_QUADS);
    glVertex2f(-1.f, -1.f);
    glVertex2f(1.f, -1.f);
    glVertex2f(1.f, 1.f);
    glVertex2f(-1.f, 1.f);
    glEnd();
    glUseProgram(0);
    glPopAttrib();
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevTexture));
    glActiveTexture(static_cast<GLenum>(active));
}

} // namespace graphicsMod::lavaGlow
