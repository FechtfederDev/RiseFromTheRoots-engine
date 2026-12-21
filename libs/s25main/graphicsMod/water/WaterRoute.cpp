// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Part waterway line of the family water (setting water_route_alpha): the route of the ships on the shader water as a
// thin dashed line instead of the road texture, with a program of its own (water/WaterSurface.waterway.*.glsl).

#include "CaptureMask.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/WaterSurface.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/core/RoundedPath.h"
#include "graphicsMod/water/WaterProgram.h"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace graphicsMod::waterSurface {
namespace reg = graphicsMod::reg;

namespace {
    // Waterways on the shader water: a thin dashed line (see drawWaterwayLines)
    const graphicsMod::glsl::Source WATERWAY_VERTEX_SHADER("water/WaterSurface.waterway.vert.glsl");
    // vLine: t along the segment (0..1), distance across in world pixels, length in world pixels, dashes.
    // Coverage of a pixel box across and along (anti-aliased ends of the dashes), in screen pixels.
    const graphicsMod::glsl::Source WATERWAY_FRAGMENT_SHADER("water/WaterSurface.waterway.frag.glsl");
    // Warm off-white, reads well on the dark water without glaring
    constexpr std::array<float, 3> WATERWAY_COLOR = {{0.93f, 0.91f, 0.84f}};

    struct LineProgram
    {
        gl::Program program;
        GLint pxPerWorld = -1, halfWidthPx = -1, opacity = -1, dashFill = -1, shadeScale = -1, color = -1;
    };

    struct LineState
    {
        LineProgram prog;
    };
    /// Name of the waterway line in the fallback (it has no switch of its own; water_route_alpha only dims it)
    constexpr const char* FALLBACK_NAME = "water_route";
    /// The program belongs to a GL context: a new one creates it again
    void releaseLineGl(bool /*contextCurrent*/);
    LineState& lineState()
    {
        static LineState s;
        static const bool registered = (graphicsMod::glContext::addReleaser(releaseLineGl), true);
        (void)registered;
        return s;
    }
    void releaseLineGl(bool /*contextCurrent*/)
    {
        LineState& s = lineState();
        s.prog = LineProgram{};
    }

    /// Program of the waterway line, created on first use. nullptr if the driver lacks something.
    const LineProgram* getLineProgram()
    {
        LineState& s = lineState();
        if(s.prog.program.isValid() || graphicsMod::fallback::isFailed(FALLBACK_NAME))
            return s.prog.program.isValid() ? &s.prog : nullptr;
        try
        {
            LineProgram& p = s.prog;
            p.program = linkProgram(WATERWAY_VERTEX_SHADER, WATERWAY_FRAGMENT_SHADER);
            const GLuint program = p.program.get();
            p.pxPerWorld = glGetUniformLocation(program, "uPxPerWorld");
            p.halfWidthPx = glGetUniformLocation(program, "uHalfWidthPx");
            p.opacity = glGetUniformLocation(program, "uOpacity");
            p.dashFill = glGetUniformLocation(program, "uDashFill");
            p.shadeScale = glGetUniformLocation(program, "uShadeScale");
            p.color = glGetUniformLocation(program, "uColor");
        } catch(const std::exception& e)
        {
            graphicsMod::fallback::fail(FALLBACK_NAME, e.what());
            LOG.write("Waterway line shader is not available, drawing the original waterways: %1%\n") % e.what();
            return nullptr;
        }
        return &s.prog;
    }
} // namespace

static_assert(static_cast<int>(MAX_ROUTE_ALPHA) == reg::entry(reg::Key::water_route_alpha).maxValue);
void setRouteAlpha(unsigned stage)
{
    reg::set(reg::Key::water_route_alpha, static_cast<int>(std::min(stage, MAX_ROUTE_ALPHA)));
}

unsigned getRouteAlpha()
{
    return static_cast<unsigned>(reg::value(reg::Key::water_route_alpha));
}

float getWaterwayWidthPx(float screenPxPerWorldPx)
{
    // 1.1 px zoomed out (0.5), 1.6 px at zoom 1, 2.8 px zoomed in (3)
    return std::clamp(1.6f * std::sqrt(std::max(screenPxPerWorldPx, 0.f)), 1.1f, 3.2f);
}

float getWaterwayOpacity(float screenPxPerWorldPx)
{
    // More opaque zoomed out, where the line covers few pixels
    return std::clamp(0.62f - 0.12f * std::log2(std::max(screenPxPerWorldPx, 0.01f)), 0.45f, 0.8f);
}

float getWaterwayDashPeriod(float screenPxPerWorldPx)
{
    if(!(screenPxPerWorldPx > 0.f))
        return WATERWAY_DASH_PX;
    return std::max(WATERWAY_DASH_PX, WATERWAY_MIN_PERIOD_SCREEN_PX / screenPxPerWorldPx);
}

unsigned getWaterwayDashes(float lengthPx, float periodPx)
{
    return std::max(1u, static_cast<unsigned>(std::lround(lengthPx / std::max(periodPx, 1.f))));
}

std::vector<WaterwayVertex> buildWaterwayQuads(const std::vector<WaterwaySegment>& segments, float halfExtentPx,
                                               float periodPx, float cornerTrimPx)
{
    using roundedPath::Vec2;
    std::vector<std::array<Vec2, 2>> legs;
    legs.reserve(segments.size());
    for(const WaterwaySegment& seg : segments)
        legs.push_back({{seg.from, seg.to}});
    // Bends: where exactly two segments meet at a node (a segment whose continuation is not drawn, e.g. beyond the
    // edge of the view, ends in the node; that changes only the pixels close to that node)
    const std::vector<std::array<int, 2>> next = roundedPath::findContinuations(legs);
    std::vector<WaterwayVertex> quads;
    quads.reserve(segments.size() * 4 * (3 + 2 * WATERWAY_ARC_STEPS));
    for(unsigned i = 0; i < segments.size(); i++)
    {
        const WaterwaySegment& seg = segments[i];
        const float dx = seg.to[0] - seg.from[0];
        const float dy = seg.to[1] - seg.from[1];
        const float length = std::sqrt(dx * dx + dy * dy);
        if(length <= 0.f)
            continue;
        std::array<roundedPath::Corner, 2> corners;
        for(unsigned e = 0; e < 2; e++)
        {
            const int j = next[i][e];
            if(j < 0 || !(cornerTrimPx > 0.f))
                continue;
            const Vec2& node = legs[i][e];
            const Vec2& other = legs[j][0] == node ? legs[j][1] : legs[j][0];
            corners[e] = roundedPath::makeCorner(node, legs[i][1 - e], other, cornerTrimPx);
        }
        const std::vector<roundedPath::Sample> samples =
          roundedPath::sampleLeg(seg.from, seg.to, &corners[0], &corners[1], WATERWAY_ARC_STEPS);
        const auto dashes = static_cast<float>(getWaterwayDashes(length, periodPx));
        const auto corner = [&](const roundedPath::Sample& smp, float side) {
            const float t = std::clamp(smp.along / length, 0.f, 1.f);
            const float shade = seg.shade1 + (seg.shade2 - seg.shade1) * t;
            return WaterwayVertex{t,
                                  side * halfExtentPx,
                                  length,
                                  dashes,
                                  shade,
                                  shade,
                                  shade,
                                  smp.pos[0] + side * halfExtentPx * smp.normal[0],
                                  smp.pos[1] + side * halfExtentPx * smp.normal[1]};
        };
        for(size_t k = 0; k + 1 < samples.size(); k++)
        {
            quads.push_back(corner(samples[k], -1.f));
            quads.push_back(corner(samples[k], 1.f));
            quads.push_back(corner(samples[k + 1], 1.f));
            quads.push_back(corner(samples[k + 1], -1.f));
        }
    }
    return quads;
}

bool isWaterwayLineShown(const graphicsMod::frame::FrameContext& context)
{
    return isShown(context) && !captureMask::isActive() && getLineProgram();
}

void drawWaterwayLines(const std::vector<WaterwaySegment>& segments, float shadeScale)
{
    const LineProgram* prog = getLineProgram();
    if(!prog || segments.empty())
        return;
    // Screen pixels per world pixel from the current matrices (zoom, GUI scale) and the viewport
    std::array<GLfloat, 16> projection, modelview;
    std::array<GLint, 4> viewport;
    glGetFloatv(GL_PROJECTION_MATRIX, projection.data());
    glGetFloatv(GL_MODELVIEW_MATRIX, modelview.data());
    glGetIntegerv(GL_VIEWPORT, viewport.data());
    const float pxPerWorld = std::abs(projection[0] * modelview[0]) * viewport[2] * 0.5f;
    if(!(pxPerWorld > 0.f))
        return;
    const float halfWidthPx = 0.5f * getWaterwayWidthPx(pxPerWorld);
    // One pixel beyond the line for the anti-aliased edge
    const float periodPx = getWaterwayDashPeriod(pxPerWorld);
    const std::vector<WaterwayVertex> quads =
      buildWaterwayQuads(segments, (halfWidthPx + 1.f) / pxPerWorld, periodPx, WATERWAY_CORNER_TRIM * periodPx);
    if(quads.empty())
        return;

    GLint prevBuffer = 0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glVertexPointer(2, GL_FLOAT, sizeof(WaterwayVertex), &quads[0].x);
    glTexCoordPointer(4, GL_FLOAT, sizeof(WaterwayVertex), &quads[0].t);
    glColorPointer(3, GL_FLOAT, sizeof(WaterwayVertex), &quads[0].r);
    glUseProgram(prog->program.get());
    glUniform1f(prog->pxPerWorld, pxPerWorld);
    glUniform1f(prog->halfWidthPx, halfWidthPx);
    glUniform1f(prog->opacity, getWaterwayOpacity(pxPerWorld) * ROUTE_ALPHA_STAGES[getRouteAlpha()]);
    glUniform1f(prog->dashFill, WATERWAY_DASH_FILL);
    glUniform1f(prog->shadeScale, shadeScale);
    glUniform3f(prog->color, WATERWAY_COLOR[0], WATERWAY_COLOR[1], WATERWAY_COLOR[2]);
    glDrawArrays(GL_QUADS, 0, static_cast<GLsizei>(quads.size()));
    glUseProgram(0);
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(prevBuffer));
}

const char* getWaterwayVertexShader()
{
    return WATERWAY_VERTEX_SHADER;
}

const char* getWaterwayFragmentShader()
{
    return WATERWAY_FRAGMENT_SHADER;
}

} // namespace graphicsMod::waterSurface
