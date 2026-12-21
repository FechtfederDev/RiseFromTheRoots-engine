// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/clouds/CloudShadow.h"
#include "RTTR_Assert.h"
#include "graphicsMod/GameTime.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/DevConfig.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/frame/FrameContext.h"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <stdexcept>

namespace graphicsMod::cloudShadow {

namespace {
    struct Gl
    {
        bool tried = false;
        gl::Program program;
        GLint worldCenter = -1, screenCenter = -1, worldPerScreen = -1, mapInvSize = -1, cells = -1, driftLarge = -1,
              driftSmall = -1, strength = -1;
    };

    void releaseGl(bool /*contextCurrent*/);

    Gl& gl()
    {
        static Gl g;
        static const bool registered = (glContext::addReleaser(releaseGl), true);
        (void)registered;
        return g;
    }

    void releaseGl(bool /*contextCurrent*/) { gl() = Gl(); }

    // The full screen quad of the object shadows
    const graphicsMod::glsl::Source VERTEX_SHADER("light/ObjectShadow.vert.glsl");
    const graphicsMod::glsl::Source FRAGMENT_SHADER("clouds/CloudShadow.frag.glsl");

    /// The small layer: cells of half the size, a little slower and a little off the wind, so the patches change
    /// their shape while they drift (both directions as on the screen)
    constexpr float SMALL_SPEED_SHARE = 0.7f;
    constexpr float SMALL_TURN_RAD = 0.35f;

    /// Sets the program up on first use; false if it is not available
    bool ensureProgram(Gl& g)
    {
        if(g.tried)
            return g.program.isValid();
        g.tried = true;
        try
        {
            fallback::require(glCreateShader && glUseProgram, "OpenGL 2.0 functions are missing");
            g.program = glProgram::build(VERTEX_SHADER, FRAGMENT_SHADER, "cloud shadow shader", "cloud shadow shader",
                                         "cloud shadow program");
        } catch(const std::exception& e)
        {
            reg::fail(reg::Key::cloud_shadow, e.what());
            LOG.write("Cloud shadows are not available: %1%\n") % e.what();
            return false;
        }
        const GLuint program = g.program.get();
        g.worldCenter = glGetUniformLocation(program, "worldCenter");
        g.screenCenter = glGetUniformLocation(program, "screenCenter");
        g.worldPerScreen = glGetUniformLocation(program, "worldPerScreen");
        g.mapInvSize = glGetUniformLocation(program, "mapInvSize");
        g.cells = glGetUniformLocation(program, "cells");
        g.driftLarge = glGetUniformLocation(program, "driftLarge");
        g.driftSmall = glGetUniformLocation(program, "driftSmall");
        g.strength = glGetUniformLocation(program, "strength");
        return true;
    }

    unsigned getLevel() { return static_cast<unsigned>(reg::value(reg::Key::cloud_shadow)); }

    /// Seconds of the wall clock since the first frame with clouds
    double getRealSeconds()
    {
        using Clock = std::chrono::steady_clock;
        static const Clock::time_point start = Clock::now();
        return std::chrono::duration<double>(Clock::now() - start).count();
    }

    PointF rotate(const PointF& v, float angle)
    {
        const float c = std::cos(angle), s = std::sin(angle);
        return PointF((c * v.x) - (s * v.y), (s * v.x) + (c * v.y));
    }
} // namespace

static_assert(static_cast<int>(MAX_LEVEL) == reg::entry(reg::Key::cloud_shadow).maxValue);

float getStrength(unsigned level)
{
    // Share of the light taken away under a full cloud (linear light): about 15 and 25 percent darker on the screen
    constexpr float strengths[MAX_LEVEL + 1] = {0.f, 0.3f, 0.47f};
    return strengths[std::min(level, MAX_LEVEL)];
}

unsigned getCells(float mapPx, float cellPx)
{
    RTTR_Assert(cellPx > 0.f);
    return std::max(1u, static_cast<unsigned>(std::lround(std::max(mapPx, 0.f) / cellPx)));
}

PointF getDrift(double seconds, const PointF& velocity, const PointF& mapSize)
{
    RTTR_Assert(mapSize.x > 0.f && mapSize.y > 0.f);
    return PointF(static_cast<float>(math::wrapPeriod(seconds * velocity.x, static_cast<double>(mapSize.x))),
                  static_cast<float>(math::wrapPeriod(seconds * velocity.y, static_cast<double>(mapSize.y))));
}

double getSeconds()
{
    if(reg::value(reg::Key::cloud_shadow_still) != 0)
        return 0.;
    return devConfig::isReproducible() ? gameTime::getSeconds() : getRealSeconds();
}

bool isWanted()
{
    return getLevel() > 0 && !reg::isFailed(reg::Key::cloud_shadow);
}

void apply(const View& view, unsigned width, unsigned height)
{
    if(!isWanted() || !width || !height || view.mapSize.x <= 0.f || view.mapSize.y <= 0.f || view.screenPerWorld <= 0.f)
        return;
    Gl& g = gl();
    if(!ensureProgram(g))
        return;
    const double seconds = getSeconds();
    const PointF wind = WIND_DIRECTION * WIND_SPEED_PX;
    const PointF driftLarge = getDrift(seconds, wind, view.mapSize);
    const PointF driftSmall = getDrift(seconds, rotate(wind, SMALL_TURN_RAD) * SMALL_SPEED_SHARE, view.mapSize);
    glPushAttrib(GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT | GL_VIEWPORT_BIT);
    glViewport(0, 0, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_BLEND);
    // Destination times the factor of the shader
    glBlendFunc(GL_DST_COLOR, GL_ZERO);
    glUseProgram(g.program.get());
    glUniform2f(g.worldCenter, view.worldCenter.x, view.worldCenter.y);
    glUniform2f(g.screenCenter, view.screenCenter.x, view.screenCenter.y);
    glUniform1f(g.worldPerScreen, 1.f / view.screenPerWorld);
    glUniform2f(g.mapInvSize, 1.f / view.mapSize.x, 1.f / view.mapSize.y);
    glUniform2f(g.cells, static_cast<float>(getCells(view.mapSize.x, CELL_PX)),
                static_cast<float>(getCells(view.mapSize.y * frame::GROUND_Y_SCALE, CELL_PX)));
    glUniform2f(g.driftLarge, driftLarge.x, driftLarge.y);
    glUniform2f(g.driftSmall, driftSmall.x, driftSmall.y);
    glUniform1f(g.strength, getStrength(getLevel()));
    glBegin(GL_QUADS);
    glVertex2f(-1.f, -1.f);
    glVertex2f(1.f, -1.f);
    glVertex2f(1.f, 1.f);
    glVertex2f(-1.f, 1.f);
    glEnd();
    glUseProgram(0);
    glPopAttrib();
}

} // namespace graphicsMod::cloudShadow
