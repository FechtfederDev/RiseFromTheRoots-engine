// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Fire.h"
#include "CaptureMask.h"
#include "GameTime.h"
#include "Loader.h"
#include "Register.h"
#include "Smoke.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/EffectBatch.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/frame/SpriteDraw.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "world/World.h"
#include "nodeObjs/noBase.h"
#include "gameTypes/GO_Type.h"
#include "libsiedler2/ColorBGRA.h"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace graphicsMod::fire {

namespace {
    // Quads in local coordinates (x right, h up from the origin of the sprite, in sprite pixels), GLSL 1.20 with the
    // fixed function inputs: the vertex array has the position in the world, texture coordinate 0 the local
    // coordinates.
    const graphicsMod::glsl::Source VERTEX_SHADER("light/Fire.vert.glsl");

    // Flames, sparks and embers, and the warm light of the fire on the ground around them (in the same pass: one draw
    // and one program per fire, the switches cost more than the light). The output is premultiplied: colour = emitted
    // light, alpha = how much of the ground is hidden. The hot core hides less than it emits, it lightens what is
    // behind it.
    const graphicsMod::glsl::Source FLAME_SHADER("light/Fire.flame.frag.glsl");

    // Flames in the ruin (style Ruin): the flames of the burning sprite of the original (mask texture, built from its
    // pixels), blended from one frame into the next while they rise a bit, with soft licking edges from rising noise
    // and the colour of the original flames of that heat (ramp in the mask texture). The dark parts of the rubble hide
    // the flames behind them, the flames light the heap around them, embers glow there in the rubble phase.
    // Premultiplied like the flame shader.
    const graphicsMod::glsl::Source RUIN_SHADER("light/Fire.ruin.frag.glsl");

    /// Uniforms of the flames of a fire in the batch of the effects
    struct Licks
    {
        std::array<float, 4> heap, flame, move, seed, clip, glow;
    };
    struct Ruin
    {
        std::array<float, 4> frames, rubbleMap, look, move, glow, shape;
        GLuint rubble;
    };

    gl::Program link(const char* fragment, const char* name)
    {
        return graphicsMod::glProgram::build(VERTEX_SHADER, fragment, "fire shader (vertex)",
                                             std::string("fire shader (") + name + ")",
                                             std::string("fire shader (link ") + name + ")");
    }

    struct FlameProgram
    {
        gl::Program program;
        GLint heap = -1, flameParams = -1, move = -1, seed = -1, clip = -1, glow = -1;
    };
    FlameProgram linkFlame()
    {
        FlameProgram p;
        p.program = link(FLAME_SHADER, "flame");
        p.heap = glGetUniformLocation(p.program.get(), "uHeap");
        p.flameParams = glGetUniformLocation(p.program.get(), "uFlame");
        p.move = glGetUniformLocation(p.program.get(), "uMove");
        p.seed = glGetUniformLocation(p.program.get(), "uSeed");
        p.clip = glGetUniformLocation(p.program.get(), "uClip");
        p.glow = glGetUniformLocation(p.program.get(), "uGlow");
        return p;
    }

    struct RuinProgram
    {
        gl::Program program;
        GLint mask = -1, rubble = -1, frames = -1, rubbleMap = -1, look = -1, move = -1, glow = -1, shape = -1;
    };
    RuinProgram linkRuin()
    {
        RuinProgram p;
        p.program = link(RUIN_SHADER, "ruin");
        p.mask = glGetUniformLocation(p.program.get(), "uMask");
        p.rubble = glGetUniformLocation(p.program.get(), "uRubble");
        p.frames = glGetUniformLocation(p.program.get(), "uFrames");
        p.rubbleMap = glGetUniformLocation(p.program.get(), "uRubbleMap");
        p.look = glGetUniformLocation(p.program.get(), "uLook");
        p.move = glGetUniformLocation(p.program.get(), "uMove");
        p.glow = glGetUniformLocation(p.program.get(), "uGlow");
        p.shape = glGetUniformLocation(p.program.get(), "uShape");
        return p;
    }

    /// Runs of the flames (style Licks) in the batch of the effects: program and blending (premultiplied light over
    /// what is drawn, the alpha of the target stays) once, per fire its uniforms
    struct LicksKind final : effectBatch::Kind
    {
        FlameProgram prog;
        std::vector<Licks> items;

        void begin() override
        {
            glUseProgram(prog.program.get());
            glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
        }

        void draw(unsigned item, GLint first) override
        {
            const Licks& l = items[item];
            glUniform4f(prog.heap, l.heap[0], l.heap[1], l.heap[2], l.heap[3]);
            glUniform4f(prog.flameParams, l.flame[0], l.flame[1], l.flame[2], l.flame[3]);
            glUniform4f(prog.move, l.move[0], l.move[1], l.move[2], l.move[3]);
            glUniform4f(prog.seed, l.seed[0], l.seed[1], l.seed[2], l.seed[3]);
            glUniform4f(prog.clip, l.clip[0], l.clip[1], l.clip[2], l.clip[3]);
            glUniform4f(prog.glow, l.glow[0], l.glow[1], l.glow[2], l.glow[3]);
            glDrawArrays(GL_QUADS, first, 4);
        }

        void end() override {}

        void clear() override { items.clear(); }
    };

    /// Runs of the flames in the ruin (styles Ruin and Sprites): program, blending as the licks and the mask once, per
    /// fire its uniforms and the rubble texture
    struct RuinKind final : effectBatch::Kind
    {
        RuinProgram prog;
        /// Mask texture of the burning sprites, invalid until built; maskFailed: the sprites are missing
        gl::Texture mask;
        bool maskFailed = false;
        std::vector<Ruin> items;

        void begin() override
        {
            glUseProgram(prog.program.get());
            glUniform1i(prog.mask, 0);
            glUniform1i(prog.rubble, 1);
            glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, mask.get());
        }

        void draw(unsigned item, GLint first) override
        {
            const Ruin& r = items[item];
            glUniform4f(prog.frames, r.frames[0], r.frames[1], r.frames[2], r.frames[3]);
            glUniform4f(prog.rubbleMap, r.rubbleMap[0], r.rubbleMap[1], r.rubbleMap[2], r.rubbleMap[3]);
            glUniform4f(prog.look, r.look[0], r.look[1], r.look[2], r.look[3]);
            glUniform4f(prog.move, r.move[0], r.move[1], r.move[2], r.move[3]);
            glUniform4f(prog.glow, r.glow[0], r.glow[1], r.glow[2], r.glow[3]);
            glUniform4f(prog.shape, r.shape[0], r.shape[1], r.shape[2], r.shape[3]);
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, r.rubble);
            glActiveTexture(GL_TEXTURE0);
            glDrawArrays(GL_QUADS, first, 4);
        }

        void end() override
        {
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, 0);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, 0);
            VIDEODRIVER.bindTexture(0);
        }

        void clear() override { items.clear(); }
    };

    /// Heap of the small and the big fire (centre x, centre h, half width, half height): the burning heap and the
    /// rubble of the original are 69 x 33 and 94 x 38 pixels, the ground ellipse spans about x -33..33, y -12..12
    /// and x -45..42, y -14..9 around the origin
    constexpr std::array<std::array<float, 4>, 2> HEAP = {{{0.f, -1.f, 31.f, 11.f}, {-1.5f, 2.f, 43.f, 11.f}}};
    /// Height of the highest flames at level 1 (the flames of the original reach 33 and 39 pixels above the origin)
    constexpr std::array<float, 2> FLAME_HEIGHT = {{32.f, 38.f}};
    /// Height of the plume (the dark smoke of the original rises 65 and 73 pixels)
    constexpr std::array<float, 2> SMOKE_HEIGHT = {{64.f, 80.f}};
    // Per level 1..4. The styles Ruin and Sprites use the plume of level 1 and their own look (RUIN_LOOK).
    constexpr std::array<float, 4> FLAME_SCALE = {{1.0f, 1.0f, 1.0f, 1.0f}};
    constexpr std::array<float, 4> FLAME_ALPHA = {{0.85f, 0.85f, 0.85f, 0.85f}};
    constexpr std::array<float, 4> SPARKS = {{0.04f, 0.f, 0.f, 0.f}};
    constexpr std::array<float, 4> EMBERS = {{0.8f, 0.8f, 0.8f, 0.8f}};
    constexpr std::array<float, 4> GLOW = {{0.0f, 0.08f, 0.16f, 0.08f}};
    constexpr std::array<float, 4> SMOKE_SCALE = {{1.0f, 1.0f, 1.0f, 1.0f}};
    constexpr std::array<float, 4> SMOKE_ALPHA = {{0.6f, 0.6f, 0.6f, 0.6f}};
    /// Look of the levels 2 to 4: opacity of the flames, hiding by the dark rubble, light on the heap, embers
    constexpr std::array<std::array<float, 4>, 3> RUIN_LOOK = {
      {{1.0f, 0.85f, 0.3f, 0.7f}, {1.0f, 0.85f, 0.55f, 0.9f}, {0.0f, 0.0f, 0.0f, 0.7f}}};
    /// The flames rise this many pixels while one frame of the original blends into the next
    constexpr float RUIN_RISE_PX = 1.5f;
    /// Darkness of the plume (smoke::drawPlume: 0 the smoke of the buildings, 1 the darkest soot)
    constexpr float SMOKE_DARK = 0.8f;
    /// Soot at the root of the plume (smoke::Params::soot)
    constexpr float SMOKE_SOOT = 1.f;
    /// Half width of the plume at the source per half width of the heap
    constexpr float SMOKE_WIDTH = 0.36f;
    /// Radius of the light on the ground per half width of the heap
    constexpr float GLOW_RADIUS = 2.2f;

    /// Smooth value noise in one dimension from a hash of the whole numbers (0..1)
    double noise1(double t, unsigned seed)
    {
        const auto h = [seed](unsigned i) {
            unsigned v = (i + seed) * 0x9E3779B1u;
            v ^= v >> 15;
            v *= 0x85EBCA6Bu;
            v ^= v >> 13;
            return static_cast<double>(v & 0xFFFFu) / 65535.;
        };
        const double fl = std::floor(t);
        const double f = t - fl;
        const auto i = static_cast<unsigned>(static_cast<long long>(fl) & 0xFFFFFFFFll);
        const double s = f * f * (3. - 2. * f);
        return h(i) * (1. - s) + h(i + 1u) * s;
    }
} // namespace

static_assert(static_cast<int>(MAX_LEVEL) == reg::entry(reg::Key::fire_render).maxValue);
void setLevel(unsigned level)
{
    reg::set(reg::Key::fire_render, static_cast<int>(std::min(level, MAX_LEVEL)));
}

unsigned getLevel()
{
    return static_cast<unsigned>(reg::value(reg::Key::fire_render));
}

bool isShown(const frame::FrameContext& context)
{
    return static_cast<unsigned>(reg::value(reg::Key::fire_render)) > 0 && context.isLookActive()
           && !captureMask::isActive();
}

Style getStyle(unsigned level)
{
    if(level <= 1)
        return Style::Licks;
    return level >= 4 ? Style::Sprites : Style::Ruin;
}

RuinLook getRuinLook(unsigned level)
{
    const auto& l = RUIN_LOOK[std::clamp(level, 2u, MAX_LEVEL) - 2u];
    RuinLook r;
    r.flameAlpha = l[0];
    r.hide = l[1];
    r.heapLight = l[2];
    r.embers = l[3];
    r.glow = GLOW[std::clamp(level, 2u, MAX_LEVEL) - 1u];
    return r;
}

MaskTexel classifyPixel(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    MaskTexel t;
    t.alpha = a;
    if(a == 0)
        return t;
    const float lum = 0.3f * r + 0.59f * g + 0.11f * b;
    // Bright orange to yellow (red well above blue) or white: a flame. Its heat from the brightness: the darkest orange
    // of the original flames has about 117, white 255.
    if(r >= 150 && (r - b >= 80 || lum >= 240.f))
    {
        t.flame = 255;
        t.heat = static_cast<uint8_t>(std::lround(std::clamp((lum - 110.f) / 145.f, 0.f, 1.f) * 255.f));
    } else if(lum < 40.f)
        t.charred = 255;
    return t;
}

std::vector<std::array<uint8_t, 3>> makeRamp(const std::vector<std::pair<uint8_t, std::array<uint8_t, 3>>>& pixels)
{
    std::array<std::array<double, 4>, MASK_RAMP> sum{};
    for(const auto& px : pixels)
    {
        auto& bin = sum[px.first * (MASK_RAMP - 1u) / 255u];
        for(unsigned c = 0; c < 3; c++)
            bin[c] += px.second[c];
        bin[3] += 1.;
    }
    std::vector<int> filled;
    for(unsigned i = 0; i < MASK_RAMP; i++)
        if(sum[i][3] > 0.)
            filled.push_back(static_cast<int>(i));
    std::vector<std::array<uint8_t, 3>> ramp(MASK_RAMP, std::array<uint8_t, 3>{{0, 0, 0}});
    if(filled.empty())
        return ramp;
    const auto mean = [&sum](int i, unsigned c) { return sum[i][c] / sum[i][3]; };
    for(int i = 0; i < static_cast<int>(MASK_RAMP); i++)
    {
        // Between the nearest filled bins below and above, held at the ends
        auto above = std::lower_bound(filled.begin(), filled.end(), i);
        const int hi = above == filled.end() ? filled.back() : *above;
        const int lo = above == filled.begin() ? filled.front() : (*above == i ? i : *(above - 1));
        const double t = hi == lo ? 0. : static_cast<double>(i - lo) / (hi - lo);
        for(unsigned c = 0; c < 3; c++)
            ramp[i][c] = static_cast<uint8_t>(std::lround(mean(lo, c) * (1. - t) + mean(hi, c) * t));
    }
    return ramp;
}

FrameBlend getFrameBlend(float frame)
{
    const float f = std::max(frame, 0.f);
    const auto whole = static_cast<unsigned>(std::floor(f));
    FrameBlend r;
    r.a = whole % MASK_FRAMES;
    r.b = (whole + 1u) % MASK_FRAMES;
    r.t = f - std::floor(f);
    return r;
}

Phase getPhase(unsigned progress, unsigned duration)
{
    duration = std::max(duration, 1u);
    Phase ph;
    // The original burns while progress < duration * 2 / 3, then shows the rubble
    const unsigned burnEnd = duration * 2 / 3;
    ph.burning = progress < burnEnd;
    const float p = static_cast<float>(progress) / static_cast<float>(duration);
    const float end = static_cast<float>(burnEnd) / static_cast<float>(duration);
    if(ph.burning)
    {
        // Full fire for the first 30 % of the time, then smaller, nearly out where the original shows the rubble
        ph.flames = 1.f - 0.92f * math::smoothstep(0.3f, end, p);
        ph.embers = 1.f;
        ph.smoke = 0.55f + 0.45f * ph.flames;
    } else
    {
        ph.flames = 0.f;
        ph.embers = 1.f - math::smoothstep(end, end + 0.22f, p);
        ph.smoke = 0.58f * (1.f - math::smoothstep(end, end + 0.25f, p));
    }
    return ph;
}

Params getParams(unsigned level, bool big)
{
    const unsigned l = std::clamp(level, 1u, MAX_LEVEL) - 1u;
    const unsigned b = big ? 1u : 0u;
    Params p;
    p.heapX = HEAP[b][0];
    p.heapH = HEAP[b][1];
    p.heapRx = HEAP[b][2];
    p.heapRh = HEAP[b][3];
    p.flameHeight = FLAME_HEIGHT[b] * FLAME_SCALE[l];
    p.flameAlpha = FLAME_ALPHA[l];
    p.sparks = SPARKS[l];
    p.embers = EMBERS[l];
    p.glow = GLOW[l];
    p.smokeHeight = SMOKE_HEIGHT[b] * SMOKE_SCALE[l];
    p.smokeAlpha = SMOKE_ALPHA[l];
    return p;
}

unsigned getSeed(unsigned x, unsigned y)
{
    // (the hash of the smoke with its own number, so a fire differs from a plume at the same place)
    return smoke::getSeed(x, y, 16);
}

Motion getMotion(double seconds, unsigned seed)
{
    Motion m;
    // The flame noise has 0.06 cells per pixel along the rise, the hot spots drift by about two cells a second
    m.rise = static_cast<float>(math::wrapPeriod(seconds * FLAME_RISE_PX_S * 0.06, NOISE_WRAP));
    m.flicker =
      static_cast<float>(math::wrapPeriod(seconds * 2.2 + static_cast<double>((seed >> 4) & 63u), NOISE_WRAP));
    m.sparkRise = static_cast<float>(math::wrapPeriod(seconds * SPARK_RISE_PX_S, 10. * NOISE_WRAP));
    m.pulse = static_cast<float>(
      math::wrapPeriod(seconds * 2.1 + math::TWO_PI * static_cast<double>((seed >> 10) & 1023u) / 1024., math::TWO_PI));
    m.twinkle = static_cast<float>(math::wrapPeriod(seconds * 9.0, math::TWO_PI));
    m.light = static_cast<float>(0.75 + 0.25 * noise1(seconds * 5.0, seed));
    m.seedX = static_cast<float>(seed & 63u) + static_cast<float>((seed >> 6) & 255u) / 256.f;
    m.seedY = static_cast<float>((seed >> 14) & 63u) + static_cast<float>((seed >> 20) & 255u) / 256.f;
    return m;
}

unsigned getPlumeSixths(unsigned neighbours)
{
    // one or two fires side by side keep their plumes, in a burning town every second or third fire smokes
    if(neighbours < 2)
        return 6;
    return neighbours < 4 ? 3 : 2;
}

bool hasPlume(unsigned seed, unsigned neighbours)
{
    // (other bits of the seed than the ones of the motion, mixed, so neighbouring fires do not choose alike)
    const unsigned h = ((seed >> 5) * 2654435761u) >> 16;
    return h % 6u < getPlumeSixths(neighbours);
}

unsigned countNeighbours(const World& world, const MapPoint pt)
{
    unsigned n = 0;
    world.checkPointsInRadius(
      pt, CROWD_RADIUS,
      [&world, &n](const MapPoint p, unsigned) {
          const noBase* no = world.getNO(p);
          if(no && no->getGOT() == GO_Type::Fire)
              n++;
          return false;
      },
      false);
    return n;
}

/// The kinds of the fire in the batch of the effects with their programs and the mask texture
struct Renderer::Gl
{
    LicksKind licks;
    RuinKind ruins;

    /// The programs for the current GL context, created on first use. false if the driver lacks something.
    bool ensurePrograms()
    {
        if(licks.prog.program.isValid() || reg::isFailed(reg::Key::fire_render))
            return licks.prog.program.isValid();
        try
        {
            graphicsMod::fallback::require(glCreateShader && glUseProgram && glBlendFuncSeparate && glActiveTexture,
                                           "OpenGL shaders (2.0) are not available");
            FlameProgram flame = linkFlame();
            RuinProgram ruin = linkRuin();
            licks.prog = std::move(flame);
            ruins.prog = std::move(ruin);
            return true;
        } catch(const std::exception& e)
        {
            reg::fail(reg::Key::fire_render, e.what());
            LOG.write("Fire shader is not available, drawing the sprites of the original: %1%\n") % e.what();
            return false;
        }
    }

    /// Mask texture of the burning sprites of the original (style Ruin), built on first use; 0 if they are missing
    GLuint getMask()
    {
        if(ruins.mask.isValid() || ruins.maskFailed)
            return ruins.mask.get();
        std::vector<uint8_t> texels(static_cast<size_t>(MASK_WIDTH) * MASK_HEIGHT * 4u, 0);
        std::vector<std::pair<uint8_t, std::array<uint8_t, 3>>> flamePixels;
        for(unsigned big = 0; big < 2; big++)
        {
            for(unsigned k = 0; k < MASK_FRAMES; k++)
            {
                const glArchivItem_Bitmap* bmp = LOADER.getMapImage(FIRE_SPRITE + MASK_FRAMES * big + k);
                if(!bmp)
                {
                    ruins.maskFailed = true;
                    LOG.write("Fire: burning sprite %1% is missing, drawing the licks instead of the ruin\n")
                      % (FIRE_SPRITE + MASK_FRAMES * big + k);
                    return 0;
                }
                const int x0 = static_cast<int>(k * MASK_CELL + MASK_ORIGIN_X) - bmp->getNx();
                const int y0 = static_cast<int>(big * MASK_CELL + MASK_ORIGIN_Y) - bmp->getNy();
                for(uint16_t y = 0; y < bmp->getHeight(); y++)
                {
                    for(uint16_t x = 0; x < bmp->getWidth(); x++)
                    {
                        const int cx = x0 + x, cy = y0 + y;
                        if(cx < static_cast<int>(k * MASK_CELL) || cx >= static_cast<int>((k + 1) * MASK_CELL)
                           || cy < static_cast<int>(big * MASK_CELL) || cy >= static_cast<int>((big + 1) * MASK_CELL))
                            continue;
                        const libsiedler2::ColorBGRA c = bmp->getPixel(x, y);
                        const MaskTexel t = classifyPixel(c.getRed(), c.getGreen(), c.getBlue(), c.getAlpha());
                        uint8_t* out = &texels[(static_cast<size_t>(cy) * MASK_WIDTH + cx) * 4u];
                        out[0] = t.heat;
                        out[1] = t.flame;
                        out[2] = t.charred;
                        out[3] = t.alpha;
                        if(t.flame)
                            flamePixels.emplace_back(t.heat,
                                                     std::array<uint8_t, 3>{{c.getRed(), c.getGreen(), c.getBlue()}});
                    }
                }
            }
        }
        // The ramp heat -> colour of the flames in the last rows (after an empty gap, so no cell reaches it)
        const std::vector<std::array<uint8_t, 3>> ramp = makeRamp(flamePixels);
        for(unsigned y = MASK_HEIGHT - 3; y < MASK_HEIGHT; y++)
        {
            for(unsigned i = 0; i < MASK_RAMP; i++)
            {
                uint8_t* out = &texels[(static_cast<size_t>(y) * MASK_WIDTH + i) * 4u];
                std::copy(ramp[i].begin(), ramp[i].end(), out);
                out[3] = 255;
            }
        }
        ruins.mask.create();
        glBindTexture(GL_TEXTURE_2D, ruins.mask.get());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, MASK_WIDTH, MASK_HEIGHT, 0, GL_RGBA, GL_UNSIGNED_BYTE, texels.data());
        glBindTexture(GL_TEXTURE_2D, 0);
        VIDEODRIVER.bindTexture(0);
        return ruins.mask.get();
    }
};

namespace {
    void drawPlume(smoke::Renderer& smoke, const Position& origin, const Params& p, const Phase& ph, float flameHeight,
                   unsigned seed)
    {
        smoke::Params sp;
        sp.height = p.smokeHeight * (0.7f + 0.3f * ph.smoke);
        sp.radius0 = SMOKE_WIDTH * p.heapRx;
        sp.radius1 = sp.radius0 * 2.6f;
        sp.lean = 0.28f;
        sp.sway = 2.4f;
        sp.alpha = p.smokeAlpha * ph.smoke;
        sp.soot = SMOKE_SOOT;
        sp.pitch = 0.55f * sp.height;
        sp.speed = sp.pitch / static_cast<float>(smoke::PERIOD_S);
        const Position source(origin.x + static_cast<int>(std::lround(p.heapX + 2.f)),
                              origin.y - static_cast<int>(std::lround(p.heapH + 0.35f * flameHeight)));
        smoke.drawPlume(source, sp, seed, SMOKE_DARK);
    }

    /// Style Licks: light on the ground, embers, flames and sparks in one quad
    void drawLicks(LicksKind& kind, const Position& origin, const Params& p, const Phase& ph, const Motion& m,
                   float flameHeight)
    {
        const float flameAlpha = p.flameAlpha * math::smoothstep(0.f, 0.15f, ph.flames);
        const float glow = p.glow * (0.65f * ph.flames + 0.35f * ph.embers) * m.light;
        if(flameHeight <= 0.f && ph.embers <= 0.f && glow <= 0.f)
            return;
        const float clipX = p.heapRx + 4.f, bottom = p.heapH - p.heapRh - 2.f;
        const float top = p.heapH + std::max(p.heapRh, 1.6f * flameHeight) + 3.f;
        const float r = GLOW_RADIUS * p.heapRx;
        const float halfW = glow > 0.f ? std::max(clipX, r) : clipX;
        std::vector<Licks>& licks = kind.items;
        licks.push_back(Licks{{p.heapX, p.heapH, p.heapRx, p.heapRh},
                              {flameHeight, flameAlpha, ph.flames > 0.f ? p.sparks : 0.f, p.embers * ph.embers},
                              {m.rise, m.flicker, m.sparkRise, m.pulse},
                              {m.seedX, m.seedY, m.twinkle, 0.f},
                              {clipX, bottom, top, 0.f},
                              {p.heapX, p.heapH, r, glow}});
        effectBatch::add(kind, static_cast<unsigned>(licks.size() - 1u),
                         effectBatch::makeQuad(origin.x, origin.y, p.heapX - halfW, p.heapX + halfW,
                                               glow > 0.f ? std::min(bottom, p.heapH - 0.5f * r) : bottom,
                                               glow > 0.f ? std::max(top, p.heapH + 0.5f * r) : top));
    }

    /// Styles Ruin and Sprites: the flames of the original frame in the rubble (Ruin), light on the heap, embers and
    /// light on the ground in one quad over the cell of the mask
    void drawRuin(RuinKind& kind, const Position& origin, bool big, const Params& p, const Phase& ph, const Motion& m,
                  float frame, const frame::SpriteTextureOf textureOf)
    {
        const RuinLook look = getRuinLook(static_cast<unsigned>(reg::value(reg::Key::fire_render)));
        const float glow = look.glow * (0.65f * ph.flames + 0.35f * ph.embers) * m.light;
        const float flames = look.flameAlpha * math::smoothstep(0.f, 0.15f, ph.flames);
        // (the light on the heap comes from its flames: in the style Sprites the sprite has its own flames)
        const float heapLight = look.flameAlpha > 0.f ? look.heapLight : 0.f;
        const float embers = look.embers * (ph.burning ? 0.f : ph.embers);
        if(flames <= 0.f && embers <= 0.f && glow <= 0.f)
            return;
        // The rubble under the flames (HD texture if the package has one)
        glArchivItem_Bitmap* rubble = LOADER.getMapImage(RUBBLE_SPRITE + (big ? 1u : 0u));
        if(!rubble)
            return;
        // (the texture as the sprite hook of the adapter draws it, set in the frame context while the world is drawn)
        if(!textureOf)
            return;
        const frame::SpriteTexture rubbleTex = textureOf(*rubble);
        const FrameBlend fb = getFrameBlend(frame);
        const float cell = static_cast<float>(MASK_CELL);
        const float r = GLOW_RADIUS * p.heapRx;
        std::vector<Ruin>& ruins = kind.items;
        ruins.push_back(Ruin{{fb.a * cell, fb.b * cell, big ? cell : 0.f, fb.t},
                             {static_cast<float>(rubble->getNx() + rubbleTex.margin),
                              static_cast<float>(rubble->getNy() + rubbleTex.margin), 1.f / rubbleTex.texSize.x,
                              1.f / rubbleTex.texSize.y},
                             {flames, look.hide, heapLight, embers},
                             {m.rise, m.seedX, m.seedY, m.pulse * 3.f},
                             {p.heapX, p.heapH, r, glow},
                             {ph.flames, RUIN_RISE_PX, 1.f / MASK_WIDTH, 1.f / MASK_HEIGHT},
                             rubbleTex.texture});
        // The cell of the mask: x -50..46, h -16..80 around the origin; wider for the light on the ground
        const float left = -static_cast<float>(MASK_ORIGIN_X), right = cell - MASK_ORIGIN_X;
        const float bottom = static_cast<float>(MASK_ORIGIN_Y) - cell, top = static_cast<float>(MASK_ORIGIN_Y);
        const auto item = static_cast<unsigned>(ruins.size() - 1u);
        if(glow > 0.f)
            effectBatch::add(kind, item,
                             effectBatch::makeQuad(origin.x, origin.y, std::min(left, p.heapX - r),
                                                   std::max(right, p.heapX + r), std::min(bottom, p.heapH - 0.5f * r),
                                                   top));
        else
            effectBatch::add(kind, item, effectBatch::makeQuad(origin.x, origin.y, left, right, bottom, top));
    }
} // namespace

Renderer::Renderer() : gl_(std::make_unique<Gl>()) {}

Renderer::~Renderer() = default;

void Renderer::release() noexcept
{
    gl_->licks.prog = FlameProgram{};
    gl_->ruins.prog = RuinProgram{};
    gl_->ruins.mask.reset();
    gl_->ruins.maskFailed = false;
}

bool Renderer::isAvailable()
{
    return gl_->ensurePrograms();
}

bool Renderer::isActive(const frame::FrameContext& context)
{
    return isShown(context) && isAvailable();
}

bool Renderer::drawsSprites(const frame::FrameContext& context)
{
    return getStyle(static_cast<unsigned>(reg::value(reg::Key::fire_render))) == Style::Sprites && isActive(context);
}

bool Renderer::draw(const frame::FrameContext& context, smoke::Renderer& smoke, const Position& origin, bool big,
                    unsigned progress, unsigned duration, float frame, unsigned seed, unsigned neighbours)
{
    if(!isActive(context))
        return false;
    const Phase ph = getPhase(progress, duration);
    if(ph.flames <= 0.f && ph.embers <= 0.f && ph.smoke <= 0.f)
        return false;
    const auto start = std::chrono::steady_clock::now();
    const Params p = getParams(static_cast<unsigned>(reg::value(reg::Key::fire_render)), big);
    const Motion m = getMotion(gameTime::getSeconds(), seed);
    const Style style = getStyle(static_cast<unsigned>(reg::value(reg::Key::fire_render)));
    // (the ruin needs the mask of the original sprites; without them it falls back to the licks)
    const GLuint mask = style == Style::Licks ? 0 : gl_->getMask();
    // Flames shrink to a quarter of their height and fade out on the last bit
    const float flameHeight = ph.flames > 0.f ? p.flameHeight * (0.25f + 0.75f * ph.flames) : 0.f;

    // Plume and flames in one batch of the effects: the one of the objects of the image, else an own one drawn at once
    const bool ownBatch = !effectBatch::isCollecting();
    if(ownBatch)
        effectBatch::begin();

    // 1. Plume over the flames (drawn before them, the flames are in front of its root)
    const bool plume = ph.smoke > 0.f && hasPlume(seed, neighbours);
    if(plume)
        drawPlume(smoke, origin, p, ph, flameHeight, seed);

    // 2. Flames, embers and light
    if(mask)
        drawRuin(gl_->ruins, origin, big, p, ph, m, frame, context.spriteTexture);
    else if(style != Style::Sprites)
        drawLicks(gl_->licks, origin, p, ph, m, flameHeight);

    if(ownBatch)
        effectBatch::end();
    stats_.fires++;
    if(plume)
        stats_.plumes++;
    stats_.cpuMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    return true;
}

const char* getVertexShader()
{
    return VERTEX_SHADER;
}

const char* getFlameShader()
{
    return FLAME_SHADER;
}

const char* getRuinShader()
{
    return RUIN_SHADER;
}

Stats Renderer::takeStats()
{
    const Stats result = stats_;
    stats_ = Stats{};
    return result;
}

} // namespace graphicsMod::fire
