// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "TerrainSnow.h"
#include "Register.h"
#include "TerrainDetail.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/frame/FrameContext.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>

namespace graphicsMod::terrainSnow {
namespace reg = graphicsMod::reg;

namespace {
    // BEGIN TERRAIN SNOW PARAMS (parsed by external benchmarks)
    // {grain, drift, hollow, light, source, softness, edge noise} per level 1 to 3
    const std::array<Params, 3> PARAMS = {{
      // 1: soft transitions and the color without the dithering, a little light, no material
      {0.f, 0.f, 0.f, 0.5f, 0.15f, 1.6f, 0.12f},
      // 2: grain, drifts and cool hollows
      {0.018f, 0.075f, 0.45f, 0.7f, 0.15f, 1.8f, 0.16f},
      // 3: stronger
      {0.03f, 0.12f, 0.7f, 0.9f, 0.12f, 2.0f, 0.2f},
    }};
    // END TERRAIN SNOW PARAMS

    // Noise texture: cells per side of the value noises, of the drift waves (along the wind, across it)
    constexpr unsigned CELLS_COARSE = 11, CELLS_FINE = 30;
    constexpr unsigned DRIFT_ALONG = 9, DRIFT_ACROSS = 34, DRIFT_FINE_ALONG = 20, DRIFT_FINE_ACROSS = 72;
    // Lattice of the lookup (rotated against the map axes, so the drifts do not run along the screen axes) and size of
    // a texel in ground pixels
    constexpr std::array<int, 4> LATTICE = {{2, 1, -1, 2}};
    constexpr float TEXEL_PX = 1.f;
    // Step of the slope towards the light in texels, gain
    constexpr float DRIFT_STEP = 1.5f, DRIFT_GAIN = 7.f;

    struct Uniforms
    {
        unsigned program = 0;
        GLint on = -1, mean = -1, param = -1, edge = -1, noise = -1, uv = -1;
    };
    struct State
    {
        gl::Texture noise;
        Uniforms uniforms;
    };
    void releaseGl(bool /*contextCurrent*/);
    State& state()
    {
        static State s;
        static const bool registered = (graphicsMod::glContext::addReleaser(releaseGl), true);
        (void)registered;
        return s;
    }
    void releaseGl(bool /*contextCurrent*/)
    {
        State& s = state();
        s.noise.reset();
        s.uniforms = Uniforms{};
    }

    constexpr math::GridHash gridHash(math::HASH_KEYS_B);

    /// Value noise in [-1, 1] at (x, y) in cells, repeating after cellsX and cellsY (quintic fade like lnoise)
    float valueNoise(float x, float y, unsigned cellsX, unsigned cellsY, uint32_t seed)
    {
        const float fx = std::floor(x), fy = std::floor(y);
        const auto wrap = [](float v, unsigned cells) {
            const auto c = static_cast<long>(cells);
            return static_cast<uint32_t>(((static_cast<long>(v) % c) + c) % c);
        };
        const uint32_t x0 = wrap(fx, cellsX), y0 = wrap(fy, cellsY), x1 = wrap(fx + 1.f, cellsX),
                       y1 = wrap(fy + 1.f, cellsY);
        const auto fade = [](float t) { return t * t * t * (t * (t * 6.f - 15.f) + 10.f); };
        const float u = fade(x - fx), v = fade(y - fy);
        const float a = gridHash.unit(x0, y0, seed) + (gridHash.unit(x1, y0, seed) - gridHash.unit(x0, y0, seed)) * u;
        const float b = gridHash.unit(x0, y1, seed) + (gridHash.unit(x1, y1, seed) - gridHash.unit(x0, y1, seed)) * u;
        return 2.f * (a + (b - a) * v) - 1.f;
    }

    /// Value noise at texel (x, y) of a texture of `size` with the given cells per side
    float noiseAt(float x, float y, unsigned size, unsigned cellsX, unsigned cellsY, uint32_t seed)
    {
        return valueNoise(x * static_cast<float>(cellsX) / static_cast<float>(size),
                          y * static_cast<float>(cellsY) / static_cast<float>(size), cellsX, cellsY, seed);
    }

    /// Height of the drifts at a texel: waves along the texture x axis, one wide and one fine
    float driftHeight(float x, float y, unsigned size)
    {
        return 0.65f * noiseAt(x, y, size, DRIFT_ALONG, DRIFT_ACROSS, 5u)
               + 0.35f * noiseAt(x, y, size, DRIFT_FINE_ALONG, DRIFT_FINE_ACROSS, 6u);
    }

    gl::Texture createNoiseTexture()
    {
        const auto levels = makeNoiseTexture(NOISE_TEXTURE_SIZE);
        gl::Texture texture;
        texture.create();
        GLint prev = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
        glBindTexture(GL_TEXTURE_2D, texture.get());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(levels.size() - 1));
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        for(unsigned l = 0; l < levels.size(); l++)
        {
            const auto n = static_cast<GLsizei>(std::max(NOISE_TEXTURE_SIZE >> l, 1u));
            glTexImage2D(GL_TEXTURE_2D, static_cast<GLint>(l), GL_RGBA8, n, n, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                         levels[l].data());
        }
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prev));
        return texture;
    }

    const graphicsMod::glsl::Source GLSL("terrain/TerrainSnow.glsl");
} // namespace

static_assert(static_cast<int>(MAX_LEVEL) == reg::entry(reg::Key::snow).maxValue);
void setLevel(unsigned level)
{
    reg::set(reg::Key::snow, static_cast<int>(std::min(level, MAX_LEVEL)));
}

unsigned getLevel()
{
    return static_cast<unsigned>(reg::value(reg::Key::snow));
}

bool isOn()
{
    return static_cast<unsigned>(reg::value(reg::Key::snow)) > 0;
}

Params getParams(unsigned level)
{
    return PARAMS[std::clamp(level, 1u, MAX_LEVEL) - 1u];
}

const char* getGlsl()
{
    return GLSL;
}

std::vector<std::vector<uint8_t>> makeNoiseTexture(unsigned size)
{
    // The sun on the ground in texels of the lattice
    const std::array<float, 2> sun = frame::getSunOnGround();
    const float dx0 = (LATTICE[0] * sun[0]) + (LATTICE[1] * sun[1]),
                dy0 = (LATTICE[2] * sun[0]) + (LATTICE[3] * sun[1]);
    const float dl = std::hypot(dx0, dy0);
    const float dx = dx0 / dl, dy = dy0 / dl;
    std::array<std::vector<float>, 4> ch;
    for(auto& c : ch)
        c.resize(static_cast<size_t>(size) * size);
    for(unsigned y = 0; y < size; y++)
    {
        for(unsigned x = 0; x < size; x++)
        {
            const size_t i = static_cast<size_t>(y) * size + x;
            const float px = static_cast<float>(x) + 0.5f, py = static_cast<float>(y) + 0.5f;
            ch[0][i] = 0.5f + 0.5f * noiseAt(px, py, size, CELLS_COARSE, CELLS_COARSE, 1u);
            ch[1][i] = 0.5f + 0.5f * noiseAt(px, py, size, CELLS_FINE, CELLS_FINE, 2u);
            // (grain: one value per texel, triangular so extremes are rarer)
            ch[2][i] =
              0.5f + 0.5f * 0.5f * ((2.f * gridHash.unit(x, y, 3u) - 1.f) + (2.f * gridHash.unit(x, y, 4u) - 1.f));
            const float h0 = driftHeight(px, py, size);
            const float h1 = driftHeight(px + DRIFT_STEP * dx, py + DRIFT_STEP * dy, size);
            ch[3][i] = 0.5f + 0.5f * std::clamp(DRIFT_GAIN * (h1 - h0) / DRIFT_STEP, -1.f, 1.f);
        }
    }
    return terrainDetail::makeMipmaps(ch, size);
}

std::array<float, 4> getNoiseUv(const std::array<float, 2>& periodPx)
{
    // As terrainMountain::getNoiseUv: uv = B * (p / period * cells), whole cells over one period of the map
    const float scale = std::sqrt(static_cast<float>(LATTICE[0] * LATTICE[3] - LATTICE[1] * LATTICE[2]));
    std::array<float, 2> perPx;
    for(unsigned i = 0; i < 2; i++)
    {
        const float cells =
          std::max(1.f, std::round(periodPx[i] / (scale * TEXEL_PX * static_cast<float>(NOISE_TEXTURE_SIZE))));
        perPx[i] = periodPx[i] > 0.f ? cells / periodPx[i] : 0.f;
    }
    return {{LATTICE[0] * perPx[0], LATTICE[1] * perPx[1], LATTICE[2] * perPx[0], LATTICE[3] * perPx[1]}};
}

bool apply(unsigned program, const std::array<float, 3>& meanColor, bool edges, const std::array<float, 2>& periodPx)
{
    State& s = state();
    Uniforms& u = s.uniforms;
    if(u.program != program)
    {
        u = Uniforms{};
        u.program = program;
        const auto loc = [&](const char* name) { return glGetUniformLocation(program, name); };
        u.on = loc("uSnowOn");
        u.mean = loc("uSnowMean");
        u.param = loc("uSnowParam");
        u.edge = loc("uSnowEdge");
        u.noise = loc("uSnowNoise");
        u.uv = loc("uSnowUv");
    }
    if(!isOn() || edges || u.on < 0)
    {
        glUniform1f(u.on, 0.f);
        return false;
    }
    const Params p = getParams(getLevel());
    glUniform1f(u.on, static_cast<float>(getLevel()));
    glUniform3fv(u.mean, 1, meanColor.data());
    glUniform4f(u.param, p.grain, p.drift, p.hollow, p.source);
    glUniform3f(u.edge, p.softness, p.edgeNoise, p.light);
    if(getLevel() >= 2)
    {
        if(!s.noise.isValid())
            s.noise = createNoiseTexture();
        GLint active = GL_TEXTURE0;
        glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
        glActiveTexture(GL_TEXTURE0 + NOISE_UNIT);
        glBindTexture(GL_TEXTURE_2D, s.noise.get());
        glActiveTexture(static_cast<GLenum>(active));
        glUniform1i(u.noise, static_cast<GLint>(NOISE_UNIT));
        glUniform4fv(u.uv, 1, getNoiseUv(periodPx).data());
    }
    return true;
}

} // namespace graphicsMod::terrainSnow
