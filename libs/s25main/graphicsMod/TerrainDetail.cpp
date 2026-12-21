// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "TerrainDetail.h"
#include "Register.h"
#include "TerrainMatte.h"
#include "TerrainPaint.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/frame/FrameContext.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>
#include <string>

namespace graphicsMod::terrainDetail {
namespace reg = graphicsMod::reg;

namespace {
    const graphicsMod::glsl::Source DETAIL_GLSL("terrain/TerrainDetail.glsl");

    // BEGIN TERRAIN DETAIL WEIGHTS (parsed by external benchmarks)
    // {patches, lichen} per Kind
    constexpr std::array<Weights, NUM_KINDS> WEIGHTS = {{
      {0.f, 0.f},    // None
      {0.20f, 0.f},  // Meadow
      {0.20f, 0.f},  // Steppe
      {0.25f, 0.f},  // Dry
      {0.28f, 0.4f}, // Rock
      {0.12f, 0.f},  // Sand
    }};
    // END TERRAIN DETAIL WEIGHTS
    // Weights times this per level
    constexpr std::array<float, MAX_LEVEL + 1> LEVEL_GAINS = {{0.f, 0.6f, 1.f, 1.5f}};
    // Per style: factor of the fine and the coarse terms, share of the detail taken away in the calm zone
    constexpr std::array<float, MAX_STYLE + 1> FINE_GAINS = {{1.f, 0.5f, 0.f, 0.5f}};
    constexpr std::array<float, MAX_STYLE + 1> COARSE_GAINS = {{1.f, 0.75f, 0.f, 0.5f}};
    constexpr std::array<float, MAX_STYLE + 1> CALM_ZONES = {{0.f, 0.7f, 0.6f, 0.2f}};
    // Calm of a node next to occupied ones: per occupied neighbour, at most
    constexpr float CALM_PER_NEIGHBOUR = 0.25f;
    constexpr float CALM_NEIGHBOURS_MAX = 0.5f;
    // Smooth magnification of the terrain texture per level (share of the interpolated texture, zoomed in)
    constexpr std::array<float, MAX_LEVEL + 1> SMOOTHING = {{0.f, 0.5f, 0.8f, 1.f}};
    // Zoom: full up to ZOOM_NEAR world pixels per screen pixel, ZOOM_FAR_GAIN from ZOOM_FAR on (zoom 0.5 = 2)
    constexpr float ZOOM_NEAR = 0.6f;
    constexpr float ZOOM_FAR = 2.f;
    constexpr float ZOOM_FAR_GAIN = 0.3f;
    // Softening of the dithering of the texture zoomed in (setting terrain_zoom_soft, per level): share of the mean of
    // the taps, widening of the taps at the closest zoom (zoom 3 shows one texel as 3 x 3 screen pixels)
    constexpr std::array<float, MAX_ZOOM_SOFT + 1> ZOOM_SOFT_STRENGTH = {{0.f, 0.5f, 0.8f, 1.f}};
    constexpr std::array<float, MAX_ZOOM_SOFT + 1> ZOOM_SOFT_WIDENING = {{1.f, 1.f, 1.5f, 2.f}};

    // BEGIN TERRAIN DETAIL LAYERS (parsed by external benchmarks)
    // Fine: about a third of a world pixel per texel (one screen pixel at zoom 3), on the screen as square (y in ground
    // pixels is sqrt(3) times the screen), not rotated so the blades stand upright; middle and coarse rotated by 18.4
    // and -26.6 degrees, isotropic on the ground. The middle layer is unused, the shader samples
    // the fine and the coarse one
    constexpr std::array<Layer, NUM_LAYERS> LAYERS = {{
      {{{0.34f, 0.5889f}}, {{1, 0, 0, 1}}},
      {{{0.6f, 0.6f}}, {{3, 1, -1, 3}}},
      {{{1.6f, 1.6f}}, {{2, -1, 1, 2}}},
    }};
    // END TERRAIN DETAIL LAYERS
    constexpr math::GridHash gridHash(math::HASH_KEYS_B);

    /// Channel with mean 0.5 and standard deviation sd (clamped to 0..1)
    void normalize(std::vector<float>& c, float sd)
    {
        double mean = 0., sq = 0.;
        for(const float v : c)
            mean += v;
        mean /= static_cast<double>(c.size());
        for(const float v : c)
            sq += (v - mean) * (v - mean);
        const double s = std::sqrt(sq / static_cast<double>(c.size()));
        for(float& v : c)
            v = std::clamp(static_cast<float>(0.5 + (v - mean) / std::max(s, 1e-6) * sd), 0.f, 1.f);
    }

    /// Grains: white noise, smoothed with 1-2-1 in both directions (wraps around)
    std::vector<float> makeGrain(unsigned n)
    {
        std::vector<float> w(n * n), t(n * n);
        for(unsigned y = 0; y < n; y++)
            for(unsigned x = 0; x < n; x++)
                w[y * n + x] = gridHash.unit(x, y, 1);
        for(unsigned y = 0; y < n; y++)
            for(unsigned x = 0; x < n; x++)
                t[y * n + x] = 0.25f * w[y * n + math::wrapIndex(int(x) - 1, n)] + 0.5f * w[y * n + x]
                               + 0.25f * w[y * n + math::wrapIndex(int(x) + 1, n)];
        for(unsigned y = 0; y < n; y++)
            for(unsigned x = 0; x < n; x++)
                w[y * n + x] = 0.25f * t[math::wrapIndex(int(y) - 1, n) * n + x] + 0.5f * t[y * n + x]
                               + 0.25f * t[math::wrapIndex(int(y) + 1, n) * n + x];
        normalize(w, 0.2f);
        return w;
    }

    struct Uniforms
    {
        unsigned program = 0;
        GLint tex = -1, on = -1, uv0 = -1, uv2 = -1, mean = -1, patches = -1, w2 = -1;
        GLint smooth = -1, texel = -1, texMax = -1, calm = -1;
        GLint paintTex = -1, paintOn = -1, paintUv0 = -1, paintUv1 = -1, paintRelief = -1, paintMean = -1, paintW0 = -1,
              paintW1 = -1, zoomSoft = -1;
        GLint matteTex = -1, matteOn = -1, matteUv0 = -1, matteUv1 = -1, matteMean = -1, matteW0 = -1, matteW1 = -1,
              matteDry = -1;
    };

    struct State
    {
        gl::Texture texture, paintTexture, matteTexture;
        std::array<float, 4> means{}, paintMeans{}, matteMeans{};
        Uniforms uniforms;
        /// Share kept by the far zoom simplification (setFarKeep)
        float farKeep = 1.f;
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
        s.texture.reset();
        s.paintTexture.reset();
        s.matteTexture.reset();
        s.uniforms = Uniforms{};
    }

    /// Texture of mipmap levels (level 0 of size x size first), repeating
    gl::Texture createTexture(const std::vector<std::vector<uint8_t>>& levels, unsigned size)
    {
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
            const auto n = static_cast<GLsizei>(std::max(size >> l, 1u));
            glTexImage2D(GL_TEXTURE_2D, static_cast<GLint>(l), GL_RGBA8, n, n, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                         levels[l].data());
        }
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prev));
        return texture;
    }

    GLuint getTexture()
    {
        State& s = state();
        if(!s.texture.isValid())
        {
            const auto levels = makeTexture(DETAIL_TEXTURE_SIZE);
            s.means = getChannelMeans(levels[0]);
            s.texture = createTexture(levels, DETAIL_TEXTURE_SIZE);
        }
        return s.texture.get();
    }

    GLuint getPaintTexture()
    {
        State& s = state();
        if(!s.paintTexture.isValid())
        {
            const auto levels = terrainPaint::makeTexture(terrainPaint::PAINT_TEXTURE_SIZE);
            s.paintMeans = getChannelMeans(levels[0]);
            s.paintTexture = createTexture(levels, terrainPaint::PAINT_TEXTURE_SIZE);
        }
        return s.paintTexture.get();
    }

    GLuint getMatteTexture()
    {
        State& s = state();
        if(!s.matteTexture.isValid())
        {
            const auto levels = terrainMatte::makeTexture(terrainMatte::MATTE_TEXTURE_SIZE);
            s.matteMeans = getChannelMeans(levels[0]);
            s.matteTexture = createTexture(levels, terrainMatte::MATTE_TEXTURE_SIZE);
        }
        return s.matteTexture.get();
    }

    /// Binds a texture on a unit, the active unit stays
    void bindOnUnit(GLuint texture, unsigned unit)
    {
        GLint active = GL_TEXTURE0;
        glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, texture);
        glActiveTexture(static_cast<GLenum>(active));
    }
} // namespace

static_assert(static_cast<int>(MAX_LEVEL) == reg::entry(reg::Key::terrain_detail).maxValue);
void setLevel(unsigned level)
{
    reg::set(reg::Key::terrain_detail, static_cast<int>(std::min(level, MAX_LEVEL)));
}

unsigned getLevel()
{
    return static_cast<unsigned>(reg::value(reg::Key::terrain_detail));
}

static_assert(static_cast<int>(MAX_STYLE) == reg::entry(reg::Key::terrain_detail_style).maxValue);
void setStyle(unsigned style)
{
    reg::set(reg::Key::terrain_detail_style, static_cast<int>(std::min(style, MAX_STYLE)));
}

unsigned getStyle()
{
    return static_cast<unsigned>(reg::value(reg::Key::terrain_detail_style));
}

static_assert(static_cast<int>(MAX_ZOOM_SOFT) == reg::entry(reg::Key::terrain_zoom_soft).maxValue);
void setZoomSoft(unsigned level)
{
    reg::set(reg::Key::terrain_zoom_soft, static_cast<int>(std::min(level, MAX_ZOOM_SOFT)));
}

unsigned getZoomSoft()
{
    return static_cast<unsigned>(reg::value(reg::Key::terrain_zoom_soft));
}

float getZoomSoftStrength(unsigned level)
{
    return ZOOM_SOFT_STRENGTH[std::min(level, MAX_ZOOM_SOFT)];
}

float getZoomSoftWidening(unsigned level)
{
    return ZOOM_SOFT_WIDENING[std::min(level, MAX_ZOOM_SOFT)];
}

float getFineGain(unsigned style)
{
    return FINE_GAINS[std::min(style, MAX_STYLE)];
}

float getCoarseGain(unsigned style)
{
    return COARSE_GAINS[std::min(style, MAX_STYLE)];
}

float getCalmZone(unsigned style)
{
    return CALM_ZONES[std::min(style, MAX_STYLE)];
}

float getNodeCalm(bool occupied, unsigned occupiedNeighbours)
{
    if(occupied)
        return 1.f;
    return std::min(CALM_PER_NEIGHBOUR * static_cast<float>(occupiedNeighbours), CALM_NEIGHBOURS_MAX);
}

CalmScope::CalmScope(const float* data) : active_(data != nullptr)
{
    if(!active_)
        return;
    // (a client array: no buffer bound while the pointer is set, the pointer keeps that)
    GLint prevBuffer = 0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glClientActiveTexture(GL_TEXTURE0 + CALM_UNIT);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glTexCoordPointer(1, GL_FLOAT, 0, data);
    glClientActiveTexture(GL_TEXTURE0);
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(prevBuffer));
}

CalmScope::~CalmScope()
{
    if(!active_)
        return;
    glClientActiveTexture(GL_TEXTURE0 + CALM_UNIT);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glClientActiveTexture(GL_TEXTURE0);
}

float getLevelGain(unsigned level)
{
    return LEVEL_GAINS[std::min(level, MAX_LEVEL)];
}

float getSmoothing(unsigned level)
{
    return SMOOTHING[std::min(level, MAX_LEVEL)];
}

void setFarKeep(float keep)
{
    state().farKeep = keep;
}

float getFarKeep()
{
    return state().farKeep;
}

bool isOn()
{
    return static_cast<unsigned>(reg::value(reg::Key::terrain_detail)) > 0;
}

Kind getKind(unsigned landscape, bool winter, uint8_t s2Id)
{
    switch(s2Id)
    {
        // Mountains (also in the winter world): none, they look like the original until the new look of the
        // mountains (the rock detail reads as flat pebbles meters wide; Kind::Rock is kept)
        case 0x01:
        case 0x0B:
        case 0x0C:
        case 0x0D:
        case 0x22: return Kind::None;
        default: break;
    }
    // Winter: no detail
    if(winter)
        return Kind::None;
    const bool wasteland = landscape == 1;
    switch(s2Id)
    {
        // Meadows (with flowers) of the greenland, pastures of the wasteland (dry grass, Steppe); meadow on the
        // mountains of the greenland, the cobbles at the lava of the wasteland (their own look, terrainLavaGround)
        case 0x08:
        case 0x09:
        case 0x0A:
        case 0x0F:
        case 0x12: return wasteland ? Kind::Steppe : Kind::Meadow;
        // Savannah and steppe, dark and light steppe of the wasteland
        case 0x00:
        case 0x0E: return wasteland ? Kind::Dry : Kind::Steppe;
        // Desert, wasteland
        case 0x04:
        case 0x07: return wasteland ? Kind::Dry : Kind::Sand;
        default: return Kind::None;
    }
}

const Weights& getWeights(Kind kind)
{
    return WEIGHTS[std::min(static_cast<unsigned>(kind), NUM_KINDS - 1)];
}

float getZoomGain(float footprint)
{
    const float t = std::clamp((footprint - ZOOM_NEAR) / (ZOOM_FAR - ZOOM_NEAR), 0.f, 1.f);
    return 1.f + (ZOOM_FAR_GAIN - 1.f) * t * t * (3.f - 2.f * t);
}

const std::array<Layer, NUM_LAYERS>& getLayers()
{
    return LAYERS;
}

std::array<float, 4> getUvMatrix(const Layer& layer, const std::array<float, 2>& periodPx)
{
    // uv = B * (p / period * cells): after one period of the map uv moves by B * cells, integers. A texel of the
    // rotated lattice spans texel * sqrt(det) of p, so the number of cells per axis is the period over that times the
    // size.
    const auto& b = layer.lattice;
    const float scale = std::sqrt(static_cast<float>(b[0] * b[3] - b[1] * b[2]));
    std::array<float, 2> perPx;
    for(unsigned i = 0; i < 2; i++)
    {
        const float cells =
          std::max(1.f, std::round(periodPx[i] / (scale * layer.texelPx[i] * static_cast<float>(DETAIL_TEXTURE_SIZE))));
        perPx[i] = periodPx[i] > 0.f ? cells / periodPx[i] : 0.f;
    }
    return {{b[0] * perPx[0], b[1] * perPx[1], b[2] * perPx[0], b[3] * perPx[1]}};
}

std::vector<std::vector<uint8_t>> makeTexture(unsigned size)
{
    // (channels g, b and a free)
    const std::vector<float> free(size * size, 0.5f);
    return makeMipmaps({{makeGrain(size), free, free, free}}, size);
}

std::array<float, 4> getChannelMeans(const std::vector<uint8_t>& level)
{
    std::array<double, 4> sum{};
    const size_t n = level.size() / 4;
    for(size_t i = 0; i < n; i++)
        for(unsigned k = 0; k < 4; k++)
            sum[k] += level[i * 4 + k];
    std::array<float, 4> means;
    for(unsigned k = 0; k < 4; k++)
        means[k] = n ? static_cast<float>(sum[k] / static_cast<double>(n) / 255.) : 0.f;
    return means;
}

const char* getGlsl()
{
    return DETAIL_GLSL;
}

bool apply(unsigned program, Kind kind, const std::array<float, 2>& periodPx, const std::array<float, 2>& textureExtent)
{
    State& s = state();
    Uniforms& u = s.uniforms;
    if(u.program != program)
    {
        u = Uniforms{};
        u.program = program;
        const auto loc = [&](const char* name) { return glGetUniformLocation(program, name); };
        u.tex = loc("uDetailTex");
        u.on = loc("uDetailOn");
        u.uv0 = loc("uDetailUv0");
        u.uv2 = loc("uDetailUv2");
        u.mean = loc("uDetailMean");
        u.patches = loc("uDetailPatches");
        u.w2 = loc("uDetailW2");
        u.smooth = loc("uDetailSmooth");
        u.texel = loc("uDetailTexel");
        u.texMax = loc("uDetailTexMax");
        u.calm = loc("uDetailCalm");
        u.paintTex = loc("uPaintTex");
        u.paintOn = loc("uPaintOn");
        u.paintUv0 = loc("uPaintUv0");
        u.paintUv1 = loc("uPaintUv1");
        u.paintRelief = loc("uPaintRelief");
        u.paintMean = loc("uPaintMean");
        u.paintW0 = loc("uPaintW0");
        u.paintW1 = loc("uPaintW1");
        u.zoomSoft = loc("uZoomSoft");
        u.matteTex = loc("uMatteTex");
        u.matteOn = loc("uMatteOn");
        u.matteUv0 = loc("uMatteUv0");
        u.matteUv1 = loc("uMatteUv1");
        u.matteMean = loc("uMatteMean");
        u.matteW0 = loc("uMatteW0");
        u.matteW1 = loc("uMatteW1");
        u.matteDry = loc("uMatteDry");
    }
    if(!isOn() || s.farKeep <= 0.f || kind == Kind::None || u.on < 0)
    {
        glUniform1f(u.on, 0.f);
        glUniform1f(u.paintOn, 0.f);
        glUniform1f(u.matteOn, 0.f);
        return false;
    }
    bindOnUnit(getTexture(), TEXTURE_UNIT);
    glUniform1i(u.tex, static_cast<GLint>(TEXTURE_UNIT));
    glUniform1f(u.on, 1.f);
    std::array<std::array<float, 4>, NUM_LAYERS> uv;
    for(unsigned l = 0; l < NUM_LAYERS; l++)
        uv[l] = getUvMatrix(LAYERS[l], periodPx);
    glUniform4fv(u.uv0, 1, uv[0].data());
    glUniform4fv(u.uv2, 1, uv[2].data());
    glUniform4fv(u.mean, 1, s.means.data());
    const Weights& w = getWeights(kind);
    const float g = getLevelGain(getLevel()) * s.farKeep;
    // Matte: its weights by kind (the sand stays clean: less grain, no matte terms)
    const bool matte = getStyle() == static_cast<unsigned>(Style::Matte) && u.matteOn >= 0;
    const terrainMatte::Weights& mw = terrainMatte::getWeights(kind);
    const float grain = matte ? mw.grain : 1.f;
    const float f = g * getFineGain(getStyle()) * grain, c = g * getCoarseGain(getStyle()) * grain;
    glUniform1f(u.patches, w.patches * c);
    glUniform4f(u.w2, w.lichen * f, ZOOM_FAR_GAIN, ZOOM_NEAR, ZOOM_FAR);
    glUniform1f(u.calm, getCalmZone(getStyle()));
    glUniform2f(u.zoomSoft, getZoomSoftStrength(getZoomSoft()) * (matte ? mw.zoomSoft : 1.f),
                getZoomSoftWidening(getZoomSoft()));
    const bool painted = getStyle() == static_cast<unsigned>(Style::Painted) && u.paintOn >= 0;
    glUniform1f(u.paintOn, painted ? 1.f : 0.f);
    if(painted)
    {
        bindOnUnit(getPaintTexture(), PAINT_TEXTURE_UNIT);
        glUniform1i(u.paintTex, static_cast<GLint>(PAINT_TEXTURE_UNIT));
        const auto& layers = terrainPaint::getLayers();
        const auto p0 = getUvMatrix(layers[0], periodPx), p1 = getUvMatrix(layers[1], periodPx);
        glUniform4fv(u.paintUv0, 1, p0.data());
        glUniform4fv(u.paintUv1, 1, p1.data());
        // Lit edge: one fine texel (square on the screen) away from the light, along the cast shadows of the objects
        const std::array<float, 2> sun = frame::getSunOnScreen();
        const float gx = -sun[0] * layers[0].texelPx[0], gy = -sun[1] * layers[0].texelPx[1];
        glUniform4f(u.paintRelief, p0[0] * gx + p0[1] * gy, p0[2] * gx + p0[3] * gy, 0.f, 0.f);
        glUniform4fv(u.paintMean, 1, s.paintMeans.data());
        const terrainPaint::Weights& pw = terrainPaint::getWeights(kind);
        glUniform4f(u.paintW0, pw.tone * g, pw.bevel * g, pw.grass * g, pw.pebbles * g);
        glUniform4f(u.paintW1, pw.pebbleBevel * g, pw.patches * g, pw.toneCoarse * g,
                    terrainPaint::getSoftening(getLevel()));
    }
    glUniform1f(u.matteOn, matte ? 1.f : 0.f);
    if(matte)
    {
        bindOnUnit(getMatteTexture(), PAINT_TEXTURE_UNIT);
        glUniform1i(u.matteTex, static_cast<GLint>(PAINT_TEXTURE_UNIT));
        const auto& layers = terrainMatte::getLayers();
        glUniform4fv(u.matteUv0, 1, getUvMatrix(layers[0], periodPx).data());
        glUniform4fv(u.matteUv1, 1, getUvMatrix(layers[1], periodPx).data());
        glUniform4fv(u.matteMean, 1, s.matteMeans.data());
        glUniform4f(u.matteW0, mw.gaps * g, mw.gapsFine * g, mw.clumps * g, mw.sparse * g);
        glUniform4f(u.matteW1, mw.tone * g, getCalmZone(getStyle()), 0.f, 0.f);
        glUniform3fv(u.matteDry, 1, terrainMatte::getDryTint().data());
    }
    // Smooth magnification of the texture bound on unit 0 (only with its extent: terrain triangles, not the edges)
    GLint texW = 0, texH = 0;
    if(textureExtent[0] > 0.f && textureExtent[1] > 0.f)
    {
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &texW);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &texH);
    }
    const bool smooth = texW > 0 && texH > 0;
    glUniform1f(u.smooth, smooth ? getSmoothing(getLevel()) : 0.f);
    glUniform2f(u.texel, smooth ? 1.f / static_cast<float>(texW) : 0.f, smooth ? 1.f / static_cast<float>(texH) : 0.f);
    glUniform2f(u.texMax, smooth ? textureExtent[0] : 0.f, smooth ? textureExtent[1] : 0.f);
    return true;
}

} // namespace graphicsMod::terrainDetail
