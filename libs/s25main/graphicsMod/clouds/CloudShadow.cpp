// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/clouds/CloudShadow.h"
#include "RTTR_Assert.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/GlBake.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlFramebuffer.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/frame/FrameContext.h"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace graphicsMod::cloudShadow {

namespace {
    struct Gl
    {
        bool tried = false;
        gl::Program program;
        GLint worldCenter = -1, screenCenter = -1, worldPerScreen = -1, mapInvSize = -1, cells = -1, driftLarge = -1,
              driftSmall = -1, strength = -1, patternUnit = -1, hasPatternMap = -1;
        /// Pattern map: both layers baked once per map (none: no framebuffer objects or the bake failed, the shader
        /// computes them)
        bool hasNoPatternMap = false;
        glFramebuffer::Functions fb;
        gl::Program bake;
        GLint bakeCells = -1, bakeInvSize = -1;
        gl::Texture patternMap;
        /// Cells of the large layer the map was baked for
        std::array<float, 2> mapCells{};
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
    const graphicsMod::glsl::Source BAKE_SHADER("clouds/CloudShadow.bake.frag.glsl");
    /// Texture unit of the pattern map during the pass
    constexpr GLenum PATTERN_UNIT = GL_TEXTURE1;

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
        g.patternUnit = glGetUniformLocation(program, "patternMap");
        g.hasPatternMap = glGetUniformLocation(program, "hasPatternMap");
        return true;
    }

    /// Bakes the pattern map for the cells on the active texture unit if it is not there yet; false without one
    bool ensurePatternMap(Gl& g, const std::array<float, 2>& cells, const PointF& mapSize)
    {
        if(g.patternMap.isValid() && g.mapCells == cells)
            return true;
        if(g.hasNoPatternMap)
            return false;
        try
        {
            if(!g.bake.isValid())
            {
                fallback::require(g.fb.load(glContext::getProcLoader()), "framebuffer objects are not available");
                g.bake = glProgram::build(VERTEX_SHADER, BAKE_SHADER, "cloud pattern shader", "cloud pattern shader",
                                          "cloud pattern program");
                g.bakeCells = glGetUniformLocation(g.bake.get(), "cells");
                g.bakeInvSize = glGetUniformLocation(g.bake.get(), "invSize");
            }
            const std::array<unsigned, 2> size = getPatternMapSize(mapSize);
            g.patternMap = glBake::render(
              g.fb, g.bake.get(), {size[0], size[1], GL_RGBA8},
              [&] {
                  glUniform2f(g.bakeCells, cells[0], cells[1]);
                  glUniform2f(g.bakeInvSize, 1.f / static_cast<float>(size[0]), 1.f / static_cast<float>(size[1]));
              },
              "cloud pattern map");
            g.mapCells = cells;
            return true;
        } catch(const std::exception& e)
        {
            g.hasNoPatternMap = true;
            g.patternMap.reset();
            LOG.write("The cloud shadows compute their pattern (no pattern map): %1%\n") % e.what();
            return false;
        }
    }

    unsigned getLevel() { return static_cast<unsigned>(reg::value(reg::Key::cloud_shadow)); }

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

std::array<unsigned, 2> getPatternMapSize(const PointF& mapSize)
{
    RTTR_Assert(mapSize.x > 0.f && mapSize.y > 0.f);
    std::array<unsigned, 2> size;
    const std::array<float, 2> extent = {{mapSize.x, mapSize.y * frame::GROUND_Y_SCALE}};
    for(unsigned i = 0; i < 2; i++)
        size[i] = static_cast<unsigned>(
          std::clamp(std::ceil(extent[i] / PATTERN_TEXEL_PX), 1.f, static_cast<float>(MAX_PATTERN_TEXELS)));
    return size;
}

PointF getDrift(double seconds, const PointF& velocity, const PointF& mapSize)
{
    RTTR_Assert(mapSize.x > 0.f && mapSize.y > 0.f);
    return PointF(static_cast<float>(math::wrapPeriod(seconds * velocity.x, static_cast<double>(mapSize.x))),
                  static_cast<float>(math::wrapPeriod(seconds * velocity.y, static_cast<double>(mapSize.y))));
}

bool isWanted()
{
    return getLevel() > 0 && !reg::isFailed(reg::Key::cloud_shadow);
}

void apply(const frame::WorldOnScreen& view, unsigned width, unsigned height)
{
    if(!isWanted() || !width || !height || view.mapSize.x <= 0.f || view.mapSize.y <= 0.f || view.screenPerWorld <= 0.f)
        return;
    Gl& g = gl();
    if(!ensureProgram(g))
        return;
    const double seconds = frame::getWindSeconds();
    const PointF wind = frame::WIND_DIRECTION * WIND_SPEED_PX;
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
    const std::array<float, 2> cells = {
      {static_cast<float>(frame::getPatternCells(view.mapSize.x, CELL_PX)),
       static_cast<float>(frame::getPatternCells(view.mapSize.y * frame::GROUND_Y_SCALE, CELL_PX))}};
    glUniform2f(g.cells, cells[0], cells[1]);
    glActiveTexture(PATTERN_UNIT);
    const bool hasPatternMap = ensurePatternMap(g, cells, view.mapSize);
    if(hasPatternMap)
        glBindTexture(GL_TEXTURE_2D, g.patternMap.get());
    glUniform1i(g.patternUnit, static_cast<GLint>(PATTERN_UNIT - GL_TEXTURE0));
    glUniform1f(g.hasPatternMap, hasPatternMap ? 1.f : 0.f);
    glUniform2f(g.driftLarge, driftLarge.x, driftLarge.y);
    glUniform2f(g.driftSmall, driftSmall.x, driftSmall.y);
    glUniform1f(g.strength, getStrength(getLevel()));
    glBegin(GL_QUADS);
    glVertex2f(-1.f, -1.f);
    glVertex2f(1.f, -1.f);
    glVertex2f(1.f, 1.f);
    glVertex2f(-1.f, 1.f);
    glEnd();
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glUseProgram(0);
    glPopAttrib();
}

} // namespace graphicsMod::cloudShadow
