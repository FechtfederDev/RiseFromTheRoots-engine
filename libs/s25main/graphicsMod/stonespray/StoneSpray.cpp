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
        float waterX, waterY; // unit direction to the water (0, 0 if unknown)
        float exposure;       // 0 calm water ... 1 a beach at open water (getExposure)
        waterSurface::Footprint foot;
    };
    /// Share of the width of the sprite the foot of a stone takes to the sides: its outline is round, the ground at the
    /// side of its widest point shows
    constexpr float FOOT_SHARE = 0.85f;
    /// Spray at calm water as shares of the full spray (getSpraySize): a splash a third as high and wide, a fifth of
    /// the drops, a little fainter; a pond or a lake has no breaking waves, only a small splash where a ripple hits
    constexpr float CALM_THROW = 0.35f;
    constexpr float CALM_DENSITY = 0.2f;
    constexpr float CALM_ALPHA = 0.6f;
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

std::vector<Drop> getDrops(unsigned seed, unsigned wave, float tt, float throwPx, float footPx, float density,
                           float dirX, float dirY)
{
    std::vector<Drop> drops;
    if(tt < 0.f || tt > 1.f || throwPx <= 0.f)
        return drops;
    const unsigned key = seed * 31u + wave * 7919u;
    // (the direction to the water on the ground and across it, along the face of the stone)
    const float len = std::hypot(dirX, dirY);
    const float gx = len > 1e-3f ? dirX / len : 0.f, gy = len > 1e-3f ? dirY / len : 1.f;
    // A point of the ground at the distance along and across the direction to the water, as drawn (y down)
    const auto onGround = [gx, gy](float along, float across, float& x, float& y) {
        x = gx * along - gy * across;
        y = (gy * along + gx * across) * GROUND_DEPTH;
    };
    // A direction of the ground at an angle from the direction to the water, as drawn: unit vector, returns how long a
    // length of the ground in that direction is drawn (1 across the screen, GROUND_DEPTH up and down)
    const auto turned = [gx, gy](float angle, float& x, float& y) {
        const float c = std::cos(angle), s = std::sin(angle);
        x = gx * c - gy * s;
        y = (gy * c + gx * s) * GROUND_DEPTH;
        const float l = std::max(std::hypot(x, y), 1e-4f);
        x /= l;
        y /= l;
        return l;
    };
    // Foam at the impact: two flat soft patches along the face of the stone that stay a little after the burst
    const float stay = smooth(0.f, 0.1f, tt) * (1.f - smooth(0.45f, 0.95f, tt));
    for(unsigned k = 0; k < 2; ++k)
    {
        const float r = hashUnit(key, 100 + k);
        float x, y, ax, ay;
        onGround(0.15f * footPx * r, ((static_cast<float>(k) - 0.5f) * 0.8f + (r - 0.5f) * 0.3f) * footPx, x, y);
        const float drawn = turned(1.5708f, ax, ay);
        drops.push_back(makeDrop(x, y, (0.12f + 0.06f * r) * footPx, 0.55f * stay, ax, ay,
                                 0.6f * footPx * (0.8f + 0.4f * r) * drawn, FOAM_SOFT));
    }
    // Crown of foam: the water of the broken wave runs out over the surface in an arc from the face of the stone,
    // slowing down, and thins out. The arc is a band of pieces that join (BAND_SOFT); its strength and its distance
    // wander smoothly along it, so that it tears and is not a drawn circle, and it tapers to its ends
    const float crownDelay = 0.04f * hashUnit(key, 160);
    const float crownU = std::clamp((tt - crownDelay) / 0.9f, 0.f, 1.f);
    if(crownU > 0.f && crownU < 1.f && density > 0.f)
    {
        const float out = 1.f - (1.f - crownU) * (1.f - crownU);
        const float phaseA = 6.283f * hashUnit(key, 170), phaseB = 6.283f * hashUnit(key, 171);
        const float fade = smooth(0.f, 0.08f, crownU) * std::pow(1.f - crownU, 1.1f);
        // (only towards the sea: a narrower arc, its ends do not run along the shore onto the beach)
        constexpr float SPAN = 0.75f;
        for(unsigned k = 0; k < CROWN; ++k)
        {
            const float t = (static_cast<float>(k) + 0.5f) / CROWN * 2.f - 1.f;
            const float angle = t * SPAN;
            const float wander = 0.07f * std::sin(3.f * angle + phaseA) + 0.05f * std::sin(7.f * angle + phaseB);
            const float radius = throwPx * (0.15f + 0.85f * out) * (1.f + wander);
            // (torn: the strength wanders along the arc, thin water lets more of it fall away)
            const float tear = 0.5f + 0.5f * std::sin(4.f * angle + phaseB + 2.f * crownU);
            const float strength = (1.f - t * t) * (0.35f + 0.65f * std::pow(tear, 2.f - density));
            float x, y, tx, ty;
            onGround(radius * std::cos(angle), radius * std::sin(angle), x, y);
            const float drawn = turned(angle + 1.5708f, tx, ty);
            const float arc = radius * 2.f * SPAN / CROWN * drawn;
            const float width = (1.f + 0.4f * tear) * (1.f - 0.45f * crownU);
            drops.push_back(
              makeDrop(x, y, width, 0.9f * strength * fade, tx, ty, std::max(0.55f * arc, width), BAND_SOFT));
        }
    }
    // Mist: two faint flat clouds over the impact that drift out a little and hardly rise
    for(unsigned k = 0; k < 2; ++k)
    {
        const float delay = 0.03f + 0.08f * hashUnit(key, 120 + k);
        const float u = std::clamp((tt - delay) / 0.6f, 0.f, 1.f);
        if(u <= 0.f || u >= 1.f)
            continue;
        const float r = footPx * (0.35f + 0.35f * u) * (0.8f + 0.4f * hashUnit(key, 140 + k));
        float x, y, tx, ty;
        onGround(0.3f * throwPx * u, (2.f * hashUnit(key, 130 + k) - 1.f) * 0.4f * footPx, x, y);
        const float drawn = turned(1.5708f, tx, ty);
        drops.push_back(makeDrop(x, y - 0.08f * throwPx * std::sqrt(u), 0.45f * r,
                                 0.3f * smooth(0.f, 0.15f, u) * (1.f - u), tx, ty, 1.4f * r * drawn, 1.f));
    }
    // Drops: tufts torn off the broken crest that skim low over the water and fall back onto it. Each bunch has its
    // own direction, time and strength, its drops follow it with a little scatter, so the spray is uneven
    float bunchAngle[BUNCHES], bunchReach[BUNCHES], bunchDelay[BUNCHES], bunchLife[BUNCHES], bunchShow[BUNCHES];
    for(unsigned b = 0; b < BUNCHES; ++b)
    {
        bunchAngle[b] = ((static_cast<float>(b) + hashUnit(key, 800 + b)) / BUNCHES * 2.f - 1.f) * 0.65f;
        bunchReach[b] = throwPx * (0.5f + 0.6f * hashUnit(key, 810 + b));
        bunchDelay[b] = 0.08f * hashUnit(key, 820 + b);
        bunchLife[b] = 0.3f + 0.25f * hashUnit(key, 830 + b);
        bunchShow[b] = 0.35f + 0.65f * hashUnit(key, 840 + b);
    }
    for(unsigned i = 0; i < DROPS; ++i)
    {
        const unsigned b = i % BUNCHES;
        if(hashUnit(key, 200 + i) > density * bunchShow[b])
            continue;
        const float delay = bunchDelay[b] + 0.06f * hashUnit(key, 300 + i);
        const float life = bunchLife[b] * (0.75f + 0.4f * hashUnit(key, 400 + i));
        const float u = (tt - delay) / life;
        if(u <= 0.f || u >= 1.f)
            continue;
        const float angle = bunchAngle[b] + 0.3f * (hashUnit(key, 500 + i) - 0.5f);
        const float reach = bunchReach[b] * (0.6f + 0.6f * hashUnit(key, 600 + i));
        const float peak = SKIM_HEIGHT * throwPx * (0.2f + 0.8f * hashUnit(key, 601 + i) * hashUnit(key, 602 + i));
        // (flat: out over the ground at an even pace, up and back down on a low arc)
        const float along = reach * u;
        const float up = 4.f * peak * u * (1.f - u);
        const float start = 0.3f * footPx * (2.f * hashUnit(key, 603 + i) - 1.f);
        float x, y, vx, vy;
        onGround(along * std::cos(angle), along * std::sin(angle) + start, x, y);
        onGround(reach * std::cos(angle), reach * std::sin(angle), vx, vy);
        vy -= 4.f * peak * (1.f - 2.f * u);
        const float speed = std::max(std::hypot(vx, vy), 1e-3f);
        // (a third are fine faint droplets, the rest thin streaks along their flight)
        const bool mist = i % 3 == 1;
        const float size = (mist ? 0.4f : 0.7f) + (mist ? 0.25f : 0.45f) * hashUnit(key, 700 + i);
        const float alpha = std::pow(1.f - u, 0.6f) * smooth(0.f, 0.06f, u) * (mist ? 0.35f : 0.7f);
        const float length =
          mist ? 1.3f * size : size + std::min(0.08f * speed * (0.4f + 1.0f * hashUnit(key, 710 + i)), 3.f);
        drops.push_back(
          makeDrop(x, y - up, size * (1.f - 0.4f * u), alpha, vx / speed, vy / speed, length, mist ? 1.f : 0.5f));
    }
    return drops;
}

float getExposure(const float sand, const float open)
{
    return std::clamp(open, 0.f, 1.f)
           * (waterSurface::SURF_GRASS + (1.f - waterSurface::SURF_GRASS) * std::clamp(sand, 0.f, 1.f));
}

SpraySize getSpraySize(const float exposure)
{
    const float e = std::clamp(exposure, 0.f, 1.f);
    const auto share = [e](const float calm) { return calm + (1.f - calm) * e; };
    return {share(CALM_THROW), share(CALM_DENSITY), share(CALM_ALPHA)};
}

namespace {
    uint8_t px(float v) { return static_cast<uint8_t>(std::lround(std::clamp(v, 1.f, 255.f))); }
    /// The extent of the stone as drawn from its foot (getFoot): its sides are a little wider than the foot
    Sprite getSprite(const waterSurface::Footprint& foot)
    {
        return {static_cast<float>(foot.left) / FOOT_SHARE, static_cast<float>(foot.right) / FOOT_SHARE,
                static_cast<float>(foot.front)};
    }
    /// 0 where a point (world pixels as drawn from the node, y down) lies behind the stone, 1 where it shows: beside
    /// it or in front of its foot, soft over a pixel or two
    float getUncovered(const Sprite& sprite, const float x, const float y)
    {
        const float side = std::max(x < 0.f ? sprite.left : sprite.right, 1.f);
        const float q = std::min(std::abs(x) / side, 1.f);
        const float frontAt = sprite.below * std::sqrt(1.f - q * q);
        return std::max(smooth(side - 2.f, side + 1.f, std::abs(x)), smooth(frontAt - 1.f, frontAt + 2.f, y));
    }
} // namespace

waterSurface::Footprint getFoot(const Sprite& sprite, const float reachPx)
{
    const float reach = std::max(reachPx, 1.f);
    const float left = std::max(FOOT_SHARE * sprite.left, reach);
    const float right = std::max(FOOT_SHARE * sprite.right, reach);
    const float deep = GROUND_DEPTH * std::max(left, right);
    const float front = std::min(std::max(sprite.below, 0.5f * GROUND_DEPTH * reach), deep);
    return {px(left), px(right), px(front), px(deep)};
}

float getSprayFootPx(const waterSurface::Footprint& foot, const float reachPx)
{
    return std::min(reachPx, 0.5f * static_cast<float>(foot.left + foot.right));
}

float getFootReach(const waterSurface::Footprint& foot, const float dirX, const float dirY)
{
    const float len = std::hypot(dirX, dirY);
    if(len <= 1e-3f)
        return 0.f;
    const float ax = std::max(static_cast<float>(dirX < 0.f ? foot.left : foot.right), 1.f);
    const float ay = std::max(static_cast<float>(dirY < 0.f ? foot.back : foot.front), 1.f);
    return 1.f / std::hypot(dirX / len / ax, dirY / len / ay);
}

void beginFrame()
{
    stones().clear();
}

void addObstacle(const Source& source)
{
    // (in the open water no side is nearer to the sea: the waves come against the run of the swell)
    const float len = std::hypot(source.seaX, source.seaY);
    const std::array<float, 2> wave = waterSurface::getWaveDirection();
    stones().push_back({source.x, source.y, std::clamp(source.strength, 0.f, 1.f), source.seed,
                        len > 1e-3f ? source.seaX / len : -wave[0], len > 1e-3f ? source.seaY / len : -wave[1],
                        std::clamp(source.exposure, 0.f, 1.f), source.foot});
}

unsigned getNumObstacles()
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
        const SpraySize size = getSpraySize(s.exposure);
        // (a weaker obstacle throws its spray less far: a border stone splashes at its foot, not across the water)
        const float throwPx = p.sprayPx * size.throwShare * s.weight;
        // (the origin: at the edge of the stone as drawn on the side of the water, where the wave hits it; the spray
        // runs out from there over the water, never over the land behind the stone)
        const waterSurface::Footprint foot = s.foot == waterSurface::Footprint{} ? getFoot({}, p.reachPx) : s.foot;
        const float footPx = getSprayFootPx(foot, p.reachPx);
        const Sprite drawn = getSprite(foot);
        const waterSurface::Footprint edge = {px(drawn.left), px(drawn.right), px(drawn.below), foot.back};
        const float reach = getFootReach(edge, s.waterX, s.waterY);
        const float originX = s.waterX * reach;
        const float originY = s.waterY * reach;
        for(const Drop& d : getDrops(s.seed, wave, tt, throwPx, footPx, p.density * size.densityShare, s.waterX,
                                     s.waterY / GROUND_DEPTH))
        {
            // (the stone covers what lies behind it: nothing of the spray shows over it)
            const float a = std::min(1.f, d.alpha * p.strength * p.spray * s.weight * size.alphaShare)
                            * getUncovered(drawn, originX + d.x, originY + d.y);
            if(a <= 0.003f)
                continue;
            // half width and half length in screen pixels (the width grows more slowly than the zoom, so that the
            // streaks read when zoomed out and stay fine when zoomed in)
            // (clouds and foam grow with the zoom like the stone itself)
            const float hw = d.soft >= BAND_SOFT ? std::max(d.size * spw, 1.5f) : std::max(d.size * dropScale, 1.f);
            const float hl = std::max(d.halfLength * spw, hw);
            const float cx = sx + (originX + d.x) * spw;
            const float cy = sy - (originY + d.y) * spw;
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
