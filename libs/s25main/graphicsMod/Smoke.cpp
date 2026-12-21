// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Smoke.h"
#include "CaptureMask.h"
#include "GameTime.h"
#include "Register.h"
#include "graphicsMod/EffectBatch.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/frame/FrameContext.h"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

namespace graphicsMod::smoke {

namespace {
    // Plume in local coordinates (x right, h up from the source, in sprite pixels), GLSL 1.20 with the fixed function
    // inputs: the vertex array has the position in the world, texture coordinate 0 the local coordinates.
    const graphicsMod::glsl::Source VERTEX_SHADER("light/Smoke.vert.glsl");

    const graphicsMod::glsl::Source FRAGMENT_SHADER("light/Smoke.frag.glsl");

    struct Program
    {
        gl::Program program;
        GLint shape = -1, move = -1, look = -1, seed = -1, dark = -1;
    };

    /// Uniforms of a plume in the batch of the effects
    struct Plume
    {
        std::array<float, 4> shape, move, look, seed;
        float dark;
    };
} // namespace

/// A run of plumes in the batch of the effects: the program and the blending once, per plume its uniforms
struct Renderer::Plumes final : effectBatch::Kind
{
    Program prog;
    std::vector<Plume> items;

    void begin() override
    {
        glUseProgram(prog.program.get());
        // Coverage in the alpha over what is drawn, the alpha of the target stays (like the soft roads)
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    }

    void draw(unsigned item, GLint first) override
    {
        const Plume& p = items[item];
        glUniform4f(prog.shape, p.shape[0], p.shape[1], p.shape[2], p.shape[3]);
        glUniform4f(prog.move, p.move[0], p.move[1], p.move[2], p.move[3]);
        glUniform4f(prog.look, p.look[0], p.look[1], p.look[2], p.look[3]);
        glUniform4f(prog.seed, p.seed[0], p.seed[1], p.seed[2], p.seed[3]);
        glUniform1f(prog.dark, p.dark);
        glDrawArrays(GL_QUADS, first, 4);
    }

    void end() override {}

    void clear() override { items.clear(); }

    /// The program for the current GL context, created on first use. nullptr if the driver lacks something.
    const Program* getProgram()
    {
        if(prog.program.isValid() || reg::isFailed(reg::Key::smoke_render))
            return prog.program.isValid() ? &prog : nullptr;
        try
        {
            graphicsMod::fallback::require(glCreateShader && glUseProgram && glBlendFuncSeparate,
                                           "OpenGL shaders (2.0) are not available");
            prog.program = graphicsMod::glProgram::build(VERTEX_SHADER, FRAGMENT_SHADER, "smoke shader (vertex)",
                                                         "smoke shader (fragment)", "smoke shader (link)");
            const GLuint program = prog.program.get();
            prog.shape = glGetUniformLocation(program, "uShape");
            prog.move = glGetUniformLocation(program, "uMove");
            prog.look = glGetUniformLocation(program, "uLook");
            prog.seed = glGetUniformLocation(program, "uSeed");
            prog.dark = glGetUniformLocation(program, "uDark");
            return &prog;
        } catch(const std::exception& e)
        {
            reg::fail(reg::Key::smoke_render, e.what());
            LOG.write("Smoke shader is not available, drawing the sprites of the original: %1%\n") % e.what();
            return nullptr;
        }
    }
};

namespace {
    /// Size of the plumes by smoke type (1 to 4): height and radius at the source in sprite pixels, about the size of
    /// the sprites of the original (12 x 21 to 18 x 45)
    constexpr std::array<std::array<float, 2>, 4> TYPE_SIZE = {
      {{26.f, 2.6f}, {28.f, 3.0f}, {32.f, 3.4f}, {46.f, 4.6f}}};
    constexpr std::array<float, 3> HEIGHT_SCALE = {{1.0f, 1.25f, 1.55f}};
    constexpr std::array<float, 3> WIDTH_SCALE = {{1.0f, 1.2f, 1.45f}};
    constexpr std::array<float, 3> ALPHA = {{0.42f, 0.58f, 0.76f}};
    constexpr std::array<float, 3> SOOT = {{0.35f, 0.5f, 0.65f}};
    /// Lean of the axis (the sprites of the original lean to the right, the wind blows from the left)
    constexpr float LEAN = 0.28f;
    /// Share of the radius at the top to the one at the source
    constexpr float WIDEN = 2.3f;
} // namespace

static_assert(static_cast<int>(MAX_LEVEL) == reg::entry(reg::Key::smoke_render).maxValue);
void setLevel(unsigned level)
{
    reg::set(reg::Key::smoke_render, static_cast<int>(std::min(level, MAX_LEVEL)));
}

unsigned getLevel()
{
    return static_cast<unsigned>(reg::value(reg::Key::smoke_render));
}

bool isShown(const frame::FrameContext& context)
{
    return static_cast<unsigned>(reg::value(reg::Key::smoke_render)) > 0 && context.isLookActive()
           && !captureMask::isActive();
}

Params getParams(unsigned level, unsigned type)
{
    const unsigned l = std::clamp(level, 1u, MAX_LEVEL) - 1u;
    const auto& size = TYPE_SIZE[std::clamp(type, 1u, 4u) - 1u];
    Params p;
    p.height = size[0] * HEIGHT_SCALE[l];
    p.radius0 = size[1] * WIDTH_SCALE[l];
    p.radius1 = p.radius0 * WIDEN;
    p.lean = LEAN;
    p.sway = 1.6f * WIDTH_SCALE[l];
    p.alpha = ALPHA[l];
    p.soot = SOOT[l];
    p.pitch = 0.55f * p.height;
    p.speed = p.pitch / static_cast<float>(PERIOD_S);
    return p;
}

unsigned getSeed(unsigned x, unsigned y, unsigned number)
{
    // (a 32 bit finalizer of the murmur hash over the three numbers)
    unsigned h = x * 0x9E3779B1u ^ (y + 0x7F4A7C15u) * 0x85EBCA6Bu ^ (number + 1u) * 0xC2B2AE35u;
    h ^= h >> 16;
    h *= 0x85EBCA6Bu;
    h ^= h >> 13;
    h *= 0xC2B2AE35u;
    h ^= h >> 16;
    return h;
}

Motion getMotion(double seconds, unsigned seed, const Params& params)
{
    Motion m;
    m.scroll = static_cast<float>(std::fmod(seconds * params.speed, SCROLL_WRAP_PX));
    m.warpScroll = static_cast<float>(std::fmod(seconds * params.speed * 0.45, WARP_WRAP_PX));
    const double phase = static_cast<double>((seed >> 8) & 1023u) / 1024.;
    double pulse = std::fmod(seconds / PERIOD_S + phase, 1.);
    if(pulse < 0.)
        pulse += 1.;
    m.pulse = static_cast<float>(pulse);
    m.swayPhase = static_cast<float>(std::fmod(
      seconds * math::TWO_PI / 6.3 + math::TWO_PI * static_cast<double>((seed >> 18) & 1023u) / 1024., math::TWO_PI));
    m.seedX = static_cast<float>(seed & 63u) + static_cast<float>((seed >> 6) & 255u) / 256.f;
    m.seedY = static_cast<float>((seed >> 14) & 63u) + static_cast<float>((seed >> 20) & 255u) / 256.f;
    return m;
}

Renderer::Renderer() : plumes_(std::make_unique<Plumes>()) {}

Renderer::~Renderer() = default;

void Renderer::release() noexcept
{
    plumes_->prog = Program{};
}

bool Renderer::isAvailable()
{
    return plumes_->getProgram() != nullptr;
}

bool Renderer::draw(const frame::FrameContext& context, const Position& origin, unsigned type, unsigned seed)
{
    if(!isShown(context))
        return false;
    const auto start = std::chrono::steady_clock::now();
    if(!drawPlume(origin, getParams(static_cast<unsigned>(reg::value(reg::Key::smoke_render)), type), seed, 0.f))
        return false;
    stats_.plumes++;
    drawCount_++;
    stats_.cpuMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    return true;
}

bool Renderer::drawPlume(const Position& origin, const Params& p, unsigned seed, float dark)
{
    if(!isAvailable())
        return false;
    const Motion m = getMotion(gameTime::getSeconds(), seed, p);
    // Box around the plume: the axis leans, sways and the warp moves the edge by up to 0.6 radii
    const float left = -(p.radius0 * 1.5f + p.sway + 3.f);
    const float right = p.lean * p.height + p.sway + p.radius1 * 1.6f + 3.f;
    const float bottom = -3.f;
    const float top = p.height;
    // The uniforms of the plume, drawn with the batch of the effects (graphicsMod::effectBatch, at once outside of it)
    std::vector<Plume>& items = plumes_->items;
    items.push_back(Plume{{p.height, p.radius0, p.radius1, p.lean},
                          {m.scroll, m.warpScroll, m.pulse, m.swayPhase},
                          {p.alpha, p.soot, p.pitch, p.sway},
                          {m.seedX, m.seedY, left, right},
                          dark});
    effectBatch::add(*plumes_, static_cast<unsigned>(items.size() - 1u),
                     effectBatch::makeQuad(origin.x, origin.y, left, right, bottom, top));
    return true;
}

const char* getVertexShader()
{
    return VERTEX_SHADER;
}

const char* getFragmentShader()
{
    return FRAGMENT_SHADER;
}

Stats Renderer::takeStats()
{
    const Stats result = stats_;
    stats_ = Stats{};
    return result;
}

} // namespace graphicsMod::smoke
