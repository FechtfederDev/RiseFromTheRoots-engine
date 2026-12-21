// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/stonespray/StoneSpray.h"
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
#include <cstdint>
#include <stdexcept>

namespace graphicsMod::stoneSpray {

namespace {
    struct Stone
    {
        float x, y;
        float weight;
        unsigned seed;
    };
    std::vector<Stone>& stones()
    {
        static std::vector<Stone> s;
        return s;
    }

    struct Gl
    {
        bool tried = false;
        gl::Program program;
    };
    void releaseGl(bool /*contextCurrent*/);
    Gl& gl()
    {
        static Gl g;
        static const bool registered = (glContext::addReleaser(releaseGl), true);
        (void)registered;
        return g;
    }
    void releaseGl(bool) { gl() = Gl(); }

    const graphicsMod::glsl::Source VERTEX_SHADER("stonespray/StoneSpray.vert.glsl");
    const graphicsMod::glsl::Source FRAGMENT_SHADER("stonespray/StoneSpray.frag.glsl");

    bool ensureProgram(Gl& g)
    {
        if(g.tried)
            return g.program.isValid();
        g.tried = true;
        try
        {
            fallback::require(glCreateShader && glUseProgram, "OpenGL 2.0 functions are missing");
            g.program = glProgram::build(VERTEX_SHADER, FRAGMENT_SHADER, "stone spray shader", "stone spray shader",
                                         "stone spray program");
        } catch(const std::exception& e)
        {
            reg::fail(reg::Key::water_surf_stone, e.what());
            LOG.write("The spray at the stones of the shore is not available: %1%\n") % e.what();
            return false;
        }
        return true;
    }

    /// Hash of two numbers to 0 to 1 (integer, the same on every machine)
    float hashUnit(unsigned a, unsigned b)
    {
        uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA6Bu;
        h ^= h >> 15;
        h *= 0x2C1B3C6Du;
        h ^= h >> 12;
        h *= 0x297A2D39u;
        h ^= h >> 15;
        return static_cast<float>(h & 0xFFFFFFu) / static_cast<float>(0x1000000u);
    }

    float smooth(float a, float b, float x)
    {
        const float t = std::clamp((x - a) / (b - a), 0.f, 1.f);
        return t * t * (3.f - 2.f * t);
    }
} // namespace

float getBurstTime(float flowPhase, float offset)
{
    float hit = std::fmod(flowPhase + LEAD + offset, 1.f);
    if(hit < 0.f)
        hit += 1.f;
    return hit < BURST ? hit / BURST : -1.f;
}

bool isStone(bool granite, unsigned file, unsigned id)
{
    if(granite)
        return true;
    if(file == 0xFFFFu)
        return id == 502 || id == 504 || id == 511 || (id >= 551 && id <= 555);
    return file == 1 && id <= 12 && id % 2 == 0;
}

namespace {
    Drop makeDrop(float x, float y, float size, float alpha, float dirX, float dirY, float halfLength, float soft)
    {
        return {x, y, size, alpha, dirX, dirY, std::max(halfLength, size), soft};
    }
} // namespace

std::vector<Drop> getDrops(unsigned seed, unsigned wave, float tt, float throwPx, float footPx, float density)
{
    std::vector<Drop> drops;
    if(tt < 0.f || tt > 1.f || throwPx <= 0.f)
        return drops;
    const unsigned key = seed * 31u + wave * 7919u;
    // The burst is short and strong at the hit and fades while the water runs off: the swell of the foam and the veil
    const float swell = smooth(0.f, 0.08f, tt) * (1.f - smooth(0.1f, 0.7f, tt));
    // Foam crown at the impact: flat white patches at the foot
    for(unsigned k = 0; k < 3; ++k)
    {
        const float r = hashUnit(key, 100 + k);
        drops.push_back(makeDrop((static_cast<float>(k) - 1.f) * 0.5f * footPx + (r - 0.5f) * 0.3f * footPx,
                                 2.f - 3.f * hashUnit(key, 110 + k), (0.2f + 0.12f * r) * footPx * swell, 0.7f * swell,
                                 1.f, 0.f, 0.55f * footPx * (0.8f + 0.4f * swell), 0.45f));
    }
    // Veil: a few translucent clouds of mist that rise over the stone, widen and thin out
    for(unsigned k = 0; k < 5; ++k)
    {
        const float delay = 0.04f + 0.1f * hashUnit(key, 120 + k);
        const float u = std::clamp((tt - delay) / 0.75f, 0.f, 1.f);
        if(u <= 0.f || u >= 1.f)
            continue;
        const float side = 2.f * hashUnit(key, 130 + k) - 1.f;
        const float rise = throwPx * (0.45f + 0.5f * hashUnit(key, 140 + k)) * std::sqrt(u);
        drops.push_back(makeDrop(side * (0.45f * footPx + 0.45f * throwPx * u), 2.f - rise, footPx * (0.4f + 0.7f * u),
                                 0.32f * smooth(0.f, 0.1f, u) * (1.f - u), 1.f, 0.f, 0.f, 1.f));
    }
    // Drops: a fan from the foot, each on a throwing parabola (gravity pulls it back), stretched along the flight
    for(unsigned i = 0; i < DROPS; ++i)
    {
        const float show = hashUnit(key, 200 + i);
        if(show > density)
            continue;
        const float delay = 0.12f * hashUnit(key, 300 + i) * hashUnit(key, 301 + i);
        const float life = 0.3f + 0.5f * hashUnit(key, 400 + i);
        const float u = (tt - delay) / life;
        if(u <= 0.f || u >= 1.f)
            continue;
        // launch angle from the vertical, mostly up and out, a few flatter ones
        const float angle = (2.f * hashUnit(key, 500 + i) - 1.f) * 1.05f;
        const float peak = throwPx * (0.45f + 1.15f * hashUnit(key, 600 + i) * hashUnit(key, 601 + i) + 0.15f);
        const float vUp = 4.f * peak;
        const float vSide = std::sin(angle) * throwPx * (0.55f + 0.8f * hashUnit(key, 602 + i));
        const float x = 0.3f * footPx * (2.f * hashUnit(key, 603 + i) - 1.f) + vSide * u;
        const float up = vUp * u - 4.f * peak * u * u;
        // velocity along the flight (up positive), the streak is as long as the drop is fast
        const float velUp = vUp - 8.f * peak * u;
        const float speed = std::max(std::hypot(vSide, velUp), 1e-3f);
        // (every other drop is a fine droplet of the mist: nearly round, small, soft; the rest are streaks)
        const bool mist = i % 2 == 1;
        const float size = (mist ? 0.5f : 0.55f) + 0.5f * hashUnit(key, 700 + i);
        // (towards the end the drops burst into mist: shorter, thinner)
        const float shrink = 1.f - 0.5f * u;
        const float alpha = std::pow(1.f - u, 0.6f) * smooth(0.f, 0.04f, u) * (mist ? 0.8f : 1.f);
        const float length = mist ? 1.4f * size : size * shrink + std::min(0.05f * speed * shrink, 5.f);
        drops.push_back(
          makeDrop(x, 2.f - up, size * shrink, alpha, vSide / speed, -velUp / speed, length, mist ? 0.9f : 0.7f));
    }
    return drops;
}

void beginFrame()
{
    stones().clear();
}

void addStone(float x, float y, unsigned steps, unsigned seed)
{
    const float weight = steps <= 1 ? 1.f : (steps == 2 ? 0.65f : 0.35f);
    stones().push_back({x, y, weight, seed});
}

unsigned getNumStones()
{
    return static_cast<unsigned>(stones().size());
}

void apply(const cloudShadow::View& view, unsigned width, unsigned height)
{
    std::vector<Stone> list;
    list.swap(stones());
    if(list.empty() || !width || !height || view.screenPerWorld <= 0.f)
        return;
    const waterSurface::StoneShore p = waterSurface::getStoneShore();
    if(!p.on || p.strength <= 0.f || reg::isFailed(reg::Key::water_surf_stone))
        return;
    Gl& g = gl();
    if(!ensureProgram(g))
        return;
    const double flowTime = waterSurface::getLastFlowTime();
    const float phase = waterSurface::getFlowPhase(flowTime);
    const unsigned wave = static_cast<unsigned>(std::floor(std::max(flowTime, 0.) / waterSurface::FLOW_PERIOD_S));
    const float spw = view.screenPerWorld;
    const float w = static_cast<float>(width), h = static_cast<float>(height);
    const float dropScale = 1.6f * std::pow(spw, 0.6f);
    const float margin = (p.sprayPx * 2.f + 40.f) * spw;

    glPushAttrib(GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT | GL_VIEWPORT_BIT);
    glViewport(0, 0, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(g.program.get());
    glBegin(GL_QUADS);
    for(const Stone& s : list)
    {
        const float sx = view.screenCenter.x + (s.x - view.worldCenter.x) * spw;
        const float sy = view.screenCenter.y - (s.y - view.worldCenter.y) * spw;
        if(sx < -margin || sy < -margin || sx > w + margin || sy > h + margin)
            continue;
        // (each stone has a phase of its own within a tenth of the cycle, so the stones do not all burst at once)
        const float offset = 0.1f * hashUnit(s.seed, 1);
        const float tt = getBurstTime(phase, offset);
        if(tt < 0.f)
            continue;
        const float footPx = p.reachPx;
        for(const Drop& d : getDrops(s.seed, wave, tt, p.sprayPx, footPx, p.density))
        {
            const float a = std::min(1.f, d.alpha * p.strength * s.weight);
            if(a <= 0.003f)
                continue;
            // half width and half length in screen pixels (the width grows more slowly than the zoom, so that the
            // streaks read when zoomed out and stay fine when zoomed in)
            const float hw = std::max(d.size * dropScale, d.soft >= 1.f ? 3.f : 1.1f);
            const float hl = std::max(d.halfLength * spw, hw);
            const float cx = sx + d.x * spw;
            const float cy = sy - d.y * spw;
            const float ex = d.dirX, ey = -d.dirY; // (screen: y up)
            const float nx = -ey, ny = ex;
            const auto corner = [&](float u, float v) {
                glTexCoord3f(u, v, a);
                glMultiTexCoord2f(GL_TEXTURE1, hl / hw, d.soft);
                glVertex2f((cx + ex * hl * u + nx * hw * v) / w * 2.f - 1.f,
                           (cy + ey * hl * u + ny * hw * v) / h * 2.f - 1.f);
            };
            corner(-1.f, -1.f);
            corner(1.f, -1.f);
            corner(1.f, 1.f);
            corner(-1.f, 1.f);
        }
    }
    glEnd();
    glUseProgram(0);
    glPopAttrib();
}

} // namespace graphicsMod::stoneSpray
