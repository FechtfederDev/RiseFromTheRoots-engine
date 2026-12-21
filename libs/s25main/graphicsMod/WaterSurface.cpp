// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "WaterSurface.h"
#include "CaptureMask.h"
#include "GameTime.h"
#include "RTTR_Assert.h"
#include "Register.h"
#include "RiverFlow.h"
#include "ShipWake.h"
#include "graphicsMod/core/DevConfig.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/core/StreamArrays.h"
#include "graphicsMod/core/TriangleBorder.h"
#include "graphicsMod/core/WorldNoise.h"
#include "graphicsMod/frame/FrameContext.h"
#include "water/WaterProgram.h"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>

namespace graphicsMod::waterSurface {
namespace reg = graphicsMod::reg;

namespace {
    // GLSL 1.20 with the fixed function inputs, so the terrain renderer keeps its vertex arrays.
    // Noise lattices wrap with the map (uBase per layer across uPeriod, graphicsMod/WorldNoise), so the waves are fixed
    // to the world and continue seamlessly where the map wraps around.
    const graphicsMod::glsl::Source VERTEX_SHADER("water/WaterSurface.vert.glsl");

    // worldNoise::getGlsl() goes after line 1
    const graphicsMod::glsl::Source FRAGMENT_SHADER("water/WaterSurface.frag.glsl");

    // Ice floes (water_floes): phase rate of their sway in radians per second of the game time (a period of about 7
    // seconds, calm as a floe in still water) and of their motion across (not in step with it)
    constexpr double FLOE_SWAY_RATE = 0.9;
    constexpr double FLOE_ACROSS_RATE = 0.63;

    const std::array<WaveLayer, NUM_WAVE_LAYERS> WAVE_LAYERS = {{
      // Lattices rotated by 26.6, 56.3, 18.4, 63.4, 33.7 and 71.6 degrees (modulo 90): no common axis
      {170.f, {{8.f, 3.f}}, {{1.f, 2.f}}},
      {83.f, {{-5.f, 7.f}}, {{-2.f, 3.f}}},
      {41.f, {{7.f, -5.f}}, {{1.f, 3.f}}},
      {20.f, {{-6.f, -3.f}}, {{-1.f, 2.f}}},
      {10.f, {{4.f, 6.f}}, {{2.f, 3.f}}},
      {5.f, {{-3.f, 4.f}}, {{-1.f, 3.f}}},
    }};

    // Natural sea (water_style 3): two still layers of large cells for the depth, two drifting layers for the caustics
    // (a few ground pixels per second in other directions: the net moves and changes slowly)
    const std::array<WaveLayer, NUM_SEA_LAYERS> SEA_LAYERS = {{
      {620.f, {{0.f, 0.f}}, {{1.f, 4.f}}},
      {290.f, {{0.f, 0.f}}, {{-3.f, 4.f}}},
      {18.f, {{2.f, 1.f}}, {{2.f, 5.f}}},
      {12.f, {{-1.5f, 1.8f}}, {{-3.f, 5.f}}},
    }};

    struct Program
    {
        gl::Program program;
        GLint period = -1, base = -1, rot = -1, shift = -1, color = -1, shadeScale = -1, groundY = -1;
        GLint texture = -1, dark = -1, depth = -1, flowPhase = -1, mud = -1, waveHeight = -1, foam = -1, floes = -1;
        GLint edge = -1, coast = -1, iceEdge = -1, iceBreaks = -1;
        GLint swamp = -1, swampShallow = -1, swampDeep = -1, swampShift = -1, coastSwamp = -1;
        GLint toxic = -1, mudSize = -1, mudShore = -1, floeLook = -1, floePack = -1, floeTexture = -1, floeUv = -1,
              floeTint = -1, floeMean = -1, snowShore = -1, coastSnow = -1;
        GLint mudLife = -1, mudNoise = -1, mudNoiseOn = -1, mudBank = -1, mudBankLook = -1;
        GLint surf = -1, seaColor = -1, surfTexture = -1, surfTextureSize = -1, swashLook = -1, surfRock = -1,
              swashEdge = -1, swashFollow = -1, surfLace = -1, pondCalm = -1;
        GLint surfCycle = -1;
        GLint river = -1, riverTexture = -1, riverTextureSize = -1, riverFlow = -1;
        GLint trainBase = -1, trainRot = -1, trainShift = -1, trainK = -1, trainPhase = -1, waves = -1;
        GLint swell = -1, swellK = -1, swellPhase = -1, swellDrift = -1, swellCapShift = -1;
        GLint sea = -1, seaBase = -1, seaRot = -1, seaShift = -1;
        GLint natural = -1, naturalCalm = -1, naturalStones = -1, stoneTexture = -1, stoneTextureSize = -1;
        GLint naturalRim = -1, naturalLake = -1, naturalLevel = -1, naturalFetch = -1, naturalPace = -1;
        GLint naturalLakeLog2 = -1;
        GLint bodyFetchTexture = -1, bodyFetchTextureSize = -1;
        GLint wake = -1, wakePts = -1;
    };

    /// Where the arrays per triangle corner of a shore distance lie in the buffer object of bindCornerArrays: the
    /// attributes (ShoreDistance::getCornerAttributes) from its start, then the share of swamp with the level water and
    /// the surf (offsets in bytes, CORNER_STRIDE per corner each; 0: not there)
    struct CornerLayout
    {
        std::size_t swamp = 0, surf = 0;
    };
    /// Floats per corner of each array in that buffer object, also of the share of swamp; as size and stride of
    /// gl*Pointer
    constexpr std::size_t CORNER_FLOATS = 4;
    constexpr auto CORNER_SIZE = static_cast<GLint>(CORNER_FLOATS);
    constexpr auto CORNER_STRIDE = static_cast<GLsizei>(CORNER_FLOATS * sizeof(float));
    static_assert(ShoreDistance::SURF_FLOATS == CORNER_FLOATS, "the surf has as many floats per corner");

    struct State
    {
        /// The arrays per triangle corner of the shore distance drawn last and its build (ShoreDistance::getSerial)
        gl::Buffer cornerBuffer;
        unsigned cornerSerial = 0;
        CornerLayout cornerLayout;
        /// Texture of the surf distance and the build of the shore it was uploaded for
        gl::Texture surfTexture;
        unsigned surfSerial = 0;
        /// Texture of the flow of the rivers (graphicsMod::riverFlow) and the build it was uploaded for
        gl::Texture riverTexture;
        unsigned riverSerial = 0;
        gl::Texture stoneTexture;
        unsigned stoneSerial = 0;
        /// Fetch of the wind of the whole water per node (water_natural calm) and the serial it is for
        gl::Texture bodyFetchTexture;
        unsigned bodyFetchSerial = 0;
        /// Baked noise of the layers 1 and 2 for the streaks of the living mud (water_toxic 4, 5) and what it was baked
        /// for
        gl::Texture mudNoiseTexture;
        std::array<float, 8> mudNoiseKey = {{0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f}};
        /// GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS of the context, -1 until asked (once: a query waits for the driver)
        GLint textureUnits = -1;
        std::string error;
        /// A program per combination of parts (see Part)
        std::map<unsigned, Program> progs;
        /// Mean color of the original water texture per GL texture
        std::map<unsigned, std::array<float, 3>> colors;
    };
    /// The programs and the colors of the water textures belong to a GL context: a new one creates them again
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
        s.progs.clear();
        s.cornerBuffer.reset();
        s.cornerSerial = 0;
        s.surfTexture.reset();
        s.riverTexture.reset();
        s.stoneTexture.reset();
        s.stoneSerial = 0;
        s.bodyFetchTexture.reset();
        s.bodyFetchSerial = 0;
        s.mudNoiseTexture.reset();
        s.mudNoiseKey = {{0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f}};
        s.textureUnits = -1;
        s.surfSerial = 0;
        s.riverSerial = 0;
        s.colors.clear();
    }

    gl::Program link(const char* vertexSource, const char* fragmentSource)
    {
        graphicsMod::fallback::require(glCreateShader && glUseProgram && glClientActiveTexture && glBufferData,
                                       "OpenGL shaders (2.0) are not available");
        return graphicsMod::glProgram::build(vertexSource, fragmentSource, "water shader (vertex)",
                                             "water shader (fragment)", "water shader (link)");
    }

    /// Program of these parts for the current GL context, created on first use. nullptr if the driver lacks something
    /// (then the water is drawn as before, whatever the parts).
    const Program* getProgram(unsigned parts)
    {
        State& s = state();
        if(reg::isFailed(reg::Key::water))
            return nullptr;
        const auto it = s.progs.find(parts);
        if(it != s.progs.end())
            return &it->second;
        try
        {
            Program p;
            p.program = link(VERTEX_SHADER, getFragmentShader(parts));
            const GLuint program = p.program.get();
            p.period = glGetUniformLocation(program, "uPeriod");
            p.base = glGetUniformLocation(program, "uBase");
            p.rot = glGetUniformLocation(program, "uRot");
            p.shift = glGetUniformLocation(program, "uShift");
            p.color = glGetUniformLocation(program, "uColor");
            p.shadeScale = glGetUniformLocation(program, "uShadeScale");
            p.groundY = glGetUniformLocation(program, "uGroundY");
            p.texture = glGetUniformLocation(program, "uTexture");
            p.dark = glGetUniformLocation(program, "uDark");
            p.depth = glGetUniformLocation(program, "uDepth");
            p.flowPhase = glGetUniformLocation(program, "uFlowPhase");
            p.mud = glGetUniformLocation(program, "uMud");
            p.waveHeight = glGetUniformLocation(program, "uWaveHeight");
            p.foam = glGetUniformLocation(program, "uFoam");
            p.floes = glGetUniformLocation(program, "uFloes");
            p.floeLook = glGetUniformLocation(program, "uFloeLook");
            p.floePack = glGetUniformLocation(program, "uFloePack");
            p.floeTexture = glGetUniformLocation(program, "uFloeTexture");
            p.floeUv = glGetUniformLocation(program, "uFloeUv");
            p.floeTint = glGetUniformLocation(program, "uFloeTint");
            p.floeMean = glGetUniformLocation(program, "uFloeMean");
            p.snowShore = glGetUniformLocation(program, "uSnowShore");
            p.coastSnow = glGetUniformLocation(program, "uCoastSnow");
            p.edge = glGetUniformLocation(program, "uEdge");
            p.coast = glGetUniformLocation(program, "uCoast");
            p.iceEdge = glGetUniformLocation(program, "uIceEdge");
            p.iceBreaks = glGetUniformLocation(program, "uIceBreaks");
            p.swamp = glGetUniformLocation(program, "uSwamp");
            p.swampShallow = glGetUniformLocation(program, "uSwampShallow");
            p.swampDeep = glGetUniformLocation(program, "uSwampDeep");
            p.swampShift = glGetUniformLocation(program, "uSwampShift");
            p.toxic = glGetUniformLocation(program, "uToxic");
            p.mudBank = glGetUniformLocation(program, "uMudBank");
            p.mudBankLook = glGetUniformLocation(program, "uMudBankLook");
            p.mudSize = glGetUniformLocation(program, "uMudSize");
            p.mudShore = glGetUniformLocation(program, "uMudShore");
            p.mudLife = glGetUniformLocation(program, "uMudLife");
            p.mudNoise = glGetUniformLocation(program, "uMudNoise");
            p.mudNoiseOn = glGetUniformLocation(program, "uMudNoiseOn");
            p.surf = glGetUniformLocation(program, "uSurf");
            p.seaColor = glGetUniformLocation(program, "uSeaColor");
            p.swashLook = glGetUniformLocation(program, "uSwashLook");
            p.surfRock = glGetUniformLocation(program, "uSurfRock");
            p.swashEdge = glGetUniformLocation(program, "uSwashEdge");
            p.swashFollow = glGetUniformLocation(program, "uSwashFollow");
            p.surfLace = glGetUniformLocation(program, "uSurfLace");
            p.pondCalm = glGetUniformLocation(program, "uPondCalm");
            p.surfCycle = glGetUniformLocation(program, "uSurfCycle");
            p.wake = glGetUniformLocation(program, "uWake");
            p.wakePts = glGetUniformLocation(program, "uWakePts");
            p.surfTexture = glGetUniformLocation(program, "uSurfTexture");
            p.surfTextureSize = glGetUniformLocation(program, "uSurfTextureSize");
            p.river = glGetUniformLocation(program, "uRiver");
            p.riverTexture = glGetUniformLocation(program, "uRiverTexture");
            p.riverTextureSize = glGetUniformLocation(program, "uRiverTextureSize");
            p.riverFlow = glGetUniformLocation(program, "uRiverFlow");
            p.coastSwamp = glGetUniformLocation(program, "uCoastSwamp");
            p.trainBase = glGetUniformLocation(program, "uTrainBase");
            p.trainRot = glGetUniformLocation(program, "uTrainRot");
            p.trainShift = glGetUniformLocation(program, "uTrainShift");
            p.trainK = glGetUniformLocation(program, "uTrainK");
            p.trainPhase = glGetUniformLocation(program, "uTrainPhase");
            p.waves = glGetUniformLocation(program, "uWaves");
            p.swell = glGetUniformLocation(program, "uSwell");
            p.swellK = glGetUniformLocation(program, "uSwellK");
            p.swellPhase = glGetUniformLocation(program, "uSwellPhase");
            p.swellDrift = glGetUniformLocation(program, "uSwellDrift");
            p.swellCapShift = glGetUniformLocation(program, "uSwellCapShift");
            p.sea = glGetUniformLocation(program, "uSea");
            p.seaBase = glGetUniformLocation(program, "uSeaBase");
            p.seaRot = glGetUniformLocation(program, "uSeaRot");
            p.seaShift = glGetUniformLocation(program, "uSeaShift");
            p.natural = glGetUniformLocation(program, "uNatural");
            p.naturalCalm = glGetUniformLocation(program, "uNaturalCalm");
            p.naturalRim = glGetUniformLocation(program, "uNaturalRim");
            p.naturalLake = glGetUniformLocation(program, "uNaturalLake");
            p.naturalFetch = glGetUniformLocation(program, "uNaturalFetch");
            p.naturalPace = glGetUniformLocation(program, "uNaturalPace");
            p.naturalLakeLog2 = glGetUniformLocation(program, "uNaturalLakeLog2");
            p.naturalLevel = glGetUniformLocation(program, "uNaturalLevel");
            p.naturalStones = glGetUniformLocation(program, "uNaturalStones");
            p.stoneTexture = glGetUniformLocation(program, "uStoneTexture");
            p.stoneTextureSize = glGetUniformLocation(program, "uStoneTextureSize");
            p.bodyFetchTexture = glGetUniformLocation(program, "uBodyFetchTexture");
            p.bodyFetchTextureSize = glGetUniformLocation(program, "uBodyFetchTextureSize");
            s.progs[parts] = std::move(p);
            if(s.progs.size() == 1)
                LOG.write("Water surface shader ready\n");
        } catch(const std::exception& e)
        {
            reg::fail(reg::Key::water, e.what());
            s.error = e.what();
            LOG.write("Water surface shader is not available, drawing the original water: %1%\n") % s.error;
            return nullptr;
        }
        return &s.progs[parts];
    }

    /// Mean color of the opaque pixels of a texture (read once from the GPU)
    std::array<float, 3> getMeanColor(unsigned texture)
    {
        State& s = state();
        const auto it = s.colors.find(texture);
        if(it != s.colors.end())
            return it->second;
        std::array<float, 3> color = {{0.2f, 0.3f, 0.45f}};
        GLint prevTexture = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTexture);
        glBindTexture(GL_TEXTURE_2D, texture);
        GLint width = 0, height = 0;
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &height);
        if(width > 0 && height > 0)
        {
            std::vector<unsigned char> pixels(static_cast<size_t>(width) * height * 4);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            std::array<double, 3> sum = {{0, 0, 0}};
            size_t count = 0;
            for(size_t i = 0; i < pixels.size(); i += 4)
            {
                if(pixels[i + 3] == 0)
                    continue;
                for(unsigned c = 0; c < 3; c++)
                    sum[c] += pixels[i + c];
                count++;
            }
            if(count)
            {
                for(unsigned c = 0; c < 3; c++)
                    color[c] = static_cast<float>(sum[c] / count / 255.);
            }
        }
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevTexture));
        s.colors[texture] = color;
        return color;
    }
} // namespace

gl::Program linkProgram(const char* vertexSource, const char* fragmentSource)
{
    return link(vertexSource, fragmentSource);
}

void setEnabled(bool enabled)
{
    reg::set(reg::Key::water, enabled ? 1 : 0);
}

bool isEnabled()
{
    return (reg::value(reg::Key::water) != 0);
}

static_assert(static_cast<int>(MAX_STYLE) == reg::entry(reg::Key::water_style).maxValue);
void setStyle(unsigned style)
{
    reg::set(reg::Key::water_style, static_cast<int>(std::min(style, MAX_STYLE)));
}

unsigned getStyle()
{
    return static_cast<unsigned>(reg::value(reg::Key::water_style));
}

static_assert(static_cast<int>(MIN_DEPTH) == reg::entry(reg::Key::water_depth).minValue);
static_assert(static_cast<int>(MAX_DEPTH) == reg::entry(reg::Key::water_depth).maxValue);
void setDepth(unsigned depth)
{
    reg::set(reg::Key::water_depth, static_cast<int>(std::clamp(depth, MIN_DEPTH, MAX_DEPTH)));
}

unsigned getDepth()
{
    return static_cast<unsigned>(reg::value(reg::Key::water_depth));
}

static_assert(static_cast<int>(MAX_SWAMP) == reg::entry(reg::Key::water_swamp).maxValue);
void setSwamp(unsigned swamp)
{
    reg::set(reg::Key::water_swamp, static_cast<int>(std::min(swamp, MAX_SWAMP)));
}

unsigned getSwamp()
{
    return static_cast<unsigned>(reg::value(reg::Key::water_swamp));
}

unsigned getFloes()
{
    return static_cast<unsigned>(reg::value(reg::Key::water_floes));
}

MudBank getMudBank()
{
    if(reg::value(reg::Key::water_mud_bank) == 0)
        return {false, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f};
    return {true,
            static_cast<float>(reg::value(reg::Key::water_mud_bank_width_px)),
            static_cast<float>(reg::value(reg::Key::water_mud_bank_shade_percent)) / 100.f,
            static_cast<float>(reg::value(reg::Key::water_mud_bank_rings)),
            static_cast<float>(reg::value(reg::Key::water_mud_bank_ring_spacing_px)),
            static_cast<float>(reg::value(reg::Key::water_mud_bank_lip_percent)) / 100.f,
            static_cast<float>(reg::value(reg::Key::water_mud_bank_soft_px)),
            static_cast<float>(reg::value(reg::Key::water_mud_bank_vary_percent)) / 100.f};
}

NaturalCoast getNaturalCoast()
{
    if(reg::value(reg::Key::water_natural) == 0)
        return {false, false, false, false, false, false, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f};
    const auto nodes = [](reg::Key key) { return static_cast<float>(reg::value(key)); };
    const float calmFetch = nodes(reg::Key::water_natural_calm_fetch_nodes);
    const float lakeFrom = nodes(reg::Key::water_natural_lake_from_nodes);
    return {reg::value(reg::Key::water_natural_shallows) != 0,
            reg::value(reg::Key::water_natural_sea) != 0,
            reg::value(reg::Key::water_natural_surf) != 0,
            reg::value(reg::Key::water_natural_calm) != 0,
            reg::value(reg::Key::water_natural_stones) != 0,
            reg::value(reg::Key::water_natural_level) != 0,
            static_cast<float>(reg::value(reg::Key::water_natural_rim_percent)) / 100.f,
            static_cast<float>(reg::value(reg::Key::water_natural_lake_percent)) / 100.f,
            calmFetch,
            std::max(nodes(reg::Key::water_natural_open_fetch_nodes), calmFetch + 1.f),
            lakeFrom,
            std::max(nodes(reg::Key::water_natural_lake_full_nodes), lakeFrom),
            nodes(reg::Key::water_natural_lake_fade_nodes),
            static_cast<float>(reg::value(reg::Key::water_natural_rim_period_s))};
}

FloePack getFloePack()
{
    if(reg::value(reg::Key::water_floes_pack) == 0)
        return {false, 0.f, 0.f, 0.f};
    return {true, static_cast<float>(reg::value(reg::Key::water_floes_pack_from)) / 100.f,
            static_cast<float>(reg::value(reg::Key::water_floes_pack_px)),
            static_cast<float>(reg::value(reg::Key::water_floes_pack_cover)) / 100.f};
}

static_assert(static_cast<int>(MAX_WET) == reg::entry(reg::Key::water_wet).maxValue);
void setWet(unsigned wet)
{
    reg::set(reg::Key::water_wet, static_cast<int>(std::min(wet, MAX_WET)));
}

unsigned getWet()
{
    return static_cast<unsigned>(reg::value(reg::Key::water_wet));
}

static_assert(static_cast<int>(MAX_MUD_SHORE) == reg::entry(reg::Key::water_mud_shore).maxValue);
void setMudShore(unsigned stage)
{
    reg::set(reg::Key::water_mud_shore, static_cast<int>(std::min(stage, MAX_MUD_SHORE)));
}

unsigned getMudShore()
{
    return static_cast<unsigned>(reg::value(reg::Key::water_mud_shore));
}

static_assert(static_cast<int>(MAX_TOXIC_LEVEL) == reg::entry(reg::Key::water_toxic).maxValue);
void setToxic(unsigned stage)
{
    reg::set(reg::Key::water_toxic, static_cast<int>(std::min(stage, MAX_TOXIC_LEVEL)));
}

unsigned getToxic()
{
    return static_cast<unsigned>(reg::value(reg::Key::water_toxic));
}

static_assert(static_cast<int>(MAX_SURF) == reg::entry(reg::Key::water_surf).maxValue);
static_assert(static_cast<int>(SNOW_SHORE_STAGE) == reg::entry(reg::Key::water_surf_winter).maxValue);
void setSurf(unsigned stage)
{
    reg::set(reg::Key::water_surf, static_cast<int>(std::min(stage, MAX_SURF)));
}

unsigned getSurf()
{
    return static_cast<unsigned>(reg::value(reg::Key::water_surf));
}

static_assert(static_cast<int>(MAX_SWASH) == reg::entry(reg::Key::water_swash).maxValue);
void setSwash(unsigned stage)
{
    reg::set(reg::Key::water_swash, static_cast<int>(std::min(stage, MAX_SWASH)));
}

unsigned getSwash()
{
    return static_cast<unsigned>(reg::value(reg::Key::water_swash));
}

static_assert(static_cast<int>(MAX_SURF_ROCK) == reg::entry(reg::Key::water_surf_rock).maxValue);
void setSurfRock(unsigned stage)
{
    reg::set(reg::Key::water_surf_rock, static_cast<int>(std::min(stage, MAX_SURF_ROCK)));
}

unsigned getSurfRock()
{
    return static_cast<unsigned>(reg::value(reg::Key::water_surf_rock));
}

static_assert(static_cast<int>(MAX_SWASH_EDGE) == reg::entry(reg::Key::water_swash_edge).maxValue);
void setSwashEdge(unsigned stage)
{
    reg::set(reg::Key::water_swash_edge, static_cast<int>(std::min(stage, MAX_SWASH_EDGE)));
}

unsigned getSwashEdge()
{
    return static_cast<unsigned>(reg::value(reg::Key::water_swash_edge));
}

bool isShown(const graphicsMod::frame::FrameContext& context)
{
    return isAvailable() && (reg::value(reg::Key::water) != 0) && !reg::isFailed(reg::Key::water)
           && context.isLookActive() && !captureMask::isActive();
}

void forgetTextureColors()
{
    state().colors.clear();
}

bool isAvailable()
{
#ifdef RTTR_WATER_SHADER
    return true;
#else
    return false;
#endif
}

const std::array<WaveLayer, NUM_WAVE_LAYERS>& getWaveLayers()
{
    return WAVE_LAYERS;
}

std::array<float, 2> getCells(const WaveLayer& layer, const std::array<float, 2>& periodPx)
{
    return worldNoise::getBase(layer.cellSize, layer.rotation, periodPx);
}

std::array<float, 2> getShift(const WaveLayer& layer, const std::array<float, 2>& cells,
                              const std::array<float, 2>& periodPx, double seconds)
{
    std::array<float, 2> shift;
    for(unsigned i = 0; i < 2; i++)
    {
        // Drift in cells, the noise repeats after `cells` cells
        const double d = seconds * layer.motion[i] * cells[i] / periodPx[i];
        double m = std::fmod(d, static_cast<double>(cells[i]));
        if(m < 0)
            m += cells[i];
        shift[i] = static_cast<float>(m);
    }
    return shift;
}

const std::array<WaveLayer, NUM_SEA_LAYERS>& getSeaLayers()
{
    return SEA_LAYERS;
}

const SeaColors& getSeaColors(Landscape landscape)
{
    return landscape == Landscape::Winter ? SEA_COLORS_WINTER : SEA_COLORS_GREENLAND;
}

const WaterProfile& getProfile(Landscape landscape)
{
    static constexpr std::array<WaterProfile, 3> profiles = {{PROFILE_GREENLAND, PROFILE_WINTER, PROFILE_WASTELAND}};
    return profiles[static_cast<unsigned>(landscape)];
}

const SwampStyle& getSwampStyle(unsigned swamp)
{
    return SWAMP_STYLES[std::clamp(swamp, 1u, MAX_SWAMP) - 1u];
}

CoastProfile getDrawnCoastProfile(Landscape landscape, ShoreKind kind)
{
    CoastProfile c = getCoastProfile(landscape, kind);
    const WetStage& wet = COAST_WET_STAGES[getWet()];
    if(landscape == Landscape::Greenland && kind == ShoreKind::Land)
        c.wet = wet.grass;
    else if(landscape == Landscape::Greenland && kind == ShoreKind::Sand)
        c.wet = wet.sand;
    else if(landscape == Landscape::Wasteland)
    {
        c.wet = MUD_WET_WIDTH;
        c.wetDark = MUD_WET_DARK;
    }
    return c;
}

const CoastProfile& getCoastProfile(Landscape landscape, ShoreKind kind)
{
    // (per landscape: sand, land, ice)
    static constexpr std::array<std::array<CoastProfile, NUM_SHORE_KINDS>, 3> profiles = {{
      {{COAST_SAND, COAST_GRASS, COAST_ICE}},
      {{COAST_RELEASED, COAST_RELEASED, COAST_ICE}},
      {{COAST_RELEASED, COAST_RELEASED, COAST_RELEASED}},
    }};
    return profiles[static_cast<unsigned>(landscape)][static_cast<unsigned>(kind)];
}

float getIceEdgeReach()
{
    float reach = ICE_EDGE_BIAS + ICE_NODE_RADIUS;
    for(const IceBreak& b : ICE_BREAKS)
        reach += b.amp;
    return reach;
}

float getShoreReach(const CoastProfile& profile)
{
    const float shares = (profile.run + profile.amp + profile.soft + std::abs(profile.line - 0.5f)) * 2.f;
    return profile.broken > 0.f ? std::max(shares, getIceEdgeReach() + 2.f * profile.soft) : shares;
}

float getShoreSignedDistance(bool secondTriangle, bool water, const std::array<unsigned, 3>& rays,
                             const std::array<float, 3>& bary)
{
    return triangleBorder::getSignedDistance(secondTriangle, water, rays, bary, ICE_NODE_RADIUS);
}

float getRiverPhase(double seconds)
{
    double phase = std::fmod(seconds / RIVER_PERIOD_S, 1.);
    if(phase < 0)
        phase += 1.;
    return static_cast<float>(phase);
}

float getFlowPhase(double seconds)
{
    double phase = std::fmod(seconds / FLOW_PERIOD_S, 1.);
    if(phase < 0)
        phase += 1.;
    return static_cast<float>(phase);
}

float getFlowCycle(double seconds)
{
    double cycle = std::fmod(std::floor(seconds / FLOW_PERIOD_S), static_cast<double>(SURF_LACE_WAVES));
    if(cycle < 0)
        cycle += SURF_LACE_WAVES;
    return static_cast<float>(cycle);
}

std::array<float, 2> getNaturalCalmPace(double seconds, float periodS)
{
    RTTR_Assert(periodS > 0.f);
    const double flowSeconds = seconds * FLOW_PERIOD_S / periodS;
    return {{getFlowPhase(flowSeconds), getFlowCycle(flowSeconds)}};
}

double getTime()
{
    return gameTime::getSeconds();
}

const char* getVertexShader()
{
    return VERTEX_SHADER;
}

const char* getPartDefine(unsigned i)
{
    static constexpr std::array<const char*, NUM_PARTS> DEFINES = {
      {"WATER_WAVES", "WATER_SEA", "WATER_SURF", "WATER_SWAMP", "WATER_MUD", "WATER_RIVER", "WATER_WAKE", "WATER_FLOES",
       "WATER_SNOW", "WATER_NATURAL"}};
    return i < NUM_PARTS ? DEFINES[i] : "";
}

const char* getFragmentShader(unsigned parts)
{
    // The defines of the parts, the functions of the world noise and of the triangle border go right after the #version
    // line (a text per variant, kept: the map does not move its elements)
    static std::map<unsigned, graphicsMod::glsl::Joined> sources;
    auto it = sources.find(parts);
    if(it == sources.end())
    {
        it = sources
               .emplace(parts, graphicsMod::glsl::Joined([parts] {
                            std::string defines = "#define WATER_VARIANT\n";
                            for(unsigned i = 0; i < NUM_PARTS; i++)
                                defines +=
                                  std::string("#define ") + getPartDefine(i) + ((parts & (1u << i)) ? " 1\n" : " 0\n");
                            std::string s = FRAGMENT_SHADER.text();
                            s.insert(s.find('\n') + 1, defines + worldNoise::getGlsl() + triangleBorder::getGlsl());
                            return s;
                        }))
               .first;
    }
    return it->second.text();
}

Info getInfo()
{
    const State& s = state();
    Info info;
    info.available = isAvailable();
    info.enabled = isEnabled();
    info.style = getStyle();
    info.waves = getWaves();
    info.depth = getDepth();
    info.swamp = getSwamp();
    info.wet = getWet();
    info.mudShore = getMudShore();
    info.surf = getSurf();
    info.swash = getSwash();
    info.surfRock = getSurfRock();
    info.swashEdge = getSwashEdge();
    info.toxic = getToxic();
    info.routeAlpha = getRouteAlpha();
    info.failed = reg::isFailed(reg::Key::water);
    info.error = s.error;
    return info;
}

namespace {
    /// Texture unit of the surf distance (ShoreDistance::getSurfTexture)
    constexpr GLenum SURF_TEXTURE_UNIT = GL_TEXTURE5;
    /// The pointer for gl*Pointer of an array at this offset in the bound buffer object
    const void* bufferOffset(std::size_t bytes) { return reinterpret_cast<const void*>(bytes); }
    /// The surf per corner (ShoreDistance::getCornerSurf) as an array on texture unit 4, from the buffer object of
    /// bindCornerArrays (bound)
    void bindSurfArrays(const CornerLayout& layout)
    {
        RTTR_Assert(layout.surf > 0);
        glClientActiveTexture(GL_TEXTURE4);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glTexCoordPointer(CORNER_SIZE, GL_FLOAT, CORNER_STRIDE, bufferOffset(layout.surf));
    }
    /// Binds GL_ARRAY_BUFFER to a buffer object holding the arrays per triangle corner of this shore distance (see
    /// CornerLayout), uploaded again when it was built anew. The terrain draws them next to its own arrays; four
    /// floats from a buffer object with their stride given, like the water layer of the coast: a Windows driver of
    /// Intel read the share of swamp from client memory, one float per corner, as swamp everywhere.
    const CornerLayout& bindCornerArrays(const ShoreDistance& shore)
    {
        State& s = state();
        if(!s.cornerBuffer.isValid())
            s.cornerBuffer.create();
        glBindBuffer(GL_ARRAY_BUFFER, s.cornerBuffer.get());
        if(s.cornerSerial == shore.getSerial())
            return s.cornerLayout;
        const std::vector<float>& attributes = shore.getCornerAttributes();
        const std::vector<float>& swamp = shore.getCornerSwamp();
        const std::vector<float>& level = shore.getCornerLevel();
        const std::vector<float>& surf = shore.getCornerSurf();
        const std::size_t numCorners = attributes.size() / CORNER_FLOATS;
        const std::size_t arrayBytes = numCorners * CORNER_FLOATS * sizeof(float);
        RTTR_Assert(swamp.empty() || swamp.size() == numCorners);
        RTTR_Assert(level.empty() || level.size() == numCorners * ShoreDistance::LEVEL_FLOATS);
        CornerLayout layout;
        std::size_t bytes = arrayBytes;
        if(!swamp.empty() || !level.empty())
        {
            layout.swamp = bytes;
            bytes += arrayBytes;
        }
        if(surf.size() >= numCorners * CORNER_FLOATS)
        {
            layout.surf = bytes;
            bytes += arrayBytes;
        }
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(bytes), nullptr, GL_STATIC_DRAW);
        graphicsMod::streamArrays::bufferSubData(GL_ARRAY_BUFFER, 0, arrayBytes, attributes.data());
        if(layout.swamp)
        {
            // (share, shade of the node, level, 1): the share of swamp as a single float per corner would give it the
            // shader, the level water (water_natural level, ShoreDistance::setLevelShade) on the free floats
            std::vector<float> swampCorners(numCorners * CORNER_FLOATS, 0.f);
            for(std::size_t i = 0; i < numCorners; i++)
            {
                swampCorners[i * CORNER_FLOATS] = swamp.empty() ? 0.f : swamp[i];
                swampCorners[i * CORNER_FLOATS + 1] = level.empty() ? 1.f : level[i * ShoreDistance::LEVEL_FLOATS];
                swampCorners[i * CORNER_FLOATS + 2] = level.empty() ? 0.f : level[i * ShoreDistance::LEVEL_FLOATS + 1];
                swampCorners[i * CORNER_FLOATS + 3] = 1.f;
            }
            graphicsMod::streamArrays::bufferSubData(GL_ARRAY_BUFFER, layout.swamp, arrayBytes, swampCorners.data());
        }
        if(layout.surf)
            graphicsMod::streamArrays::bufferSubData(GL_ARRAY_BUFFER, layout.surf, arrayBytes, surf.data());
        s.cornerSerial = shore.getSerial();
        s.cornerLayout = layout;
        return s.cornerLayout;
    }
    /// Texture of the surf distance of this shore, uploaded again when it was built anew (a new map)
    GLuint getSurfTexture(const ShoreDistance& shore)
    {
        State& s = state();
        if(s.surfTexture.isValid() && s.surfSerial == shore.getSurfSerial())
            return s.surfTexture.get();
        if(!s.surfTexture.isValid())
            s.surfTexture.create();
        GLint prev = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
        glBindTexture(GL_TEXTURE_2D, s.surfTexture.get());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        // 16 bit on two 8 bit channels (red: high byte, green: low byte) in RGBA8, which every driver has (16 bit
        // luminance is not safe on all of them, e.g. the Steam Deck). Read exactly, the shader filters (surfTexel).
        const auto size = shore.getSurfTextureSize();
        const std::vector<uint16_t>& values = shore.getSurfTexture();
        // (blue: the rock of the nearest shore, water_surf_rock)
        const std::vector<uint8_t>& rock = shore.getSurfRockTexture();
        // (alpha: the fetch of the wind, water_natural calm)
        const std::vector<uint8_t>& fetch = shore.getSurfFetchTexture();
        std::vector<uint8_t> texels(values.size() * 4u);
        for(size_t i = 0; i < values.size(); i++)
        {
            texels[i * 4] = static_cast<uint8_t>(values[i] >> 8);
            texels[i * 4 + 1] = static_cast<uint8_t>(values[i] & 0xFFu);
            texels[i * 4 + 2] = i < rock.size() ? rock[i] : 0;
            texels[i * 4 + 3] = i < fetch.size() ? fetch[i] : 255;
        }
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(size[0]), static_cast<GLsizei>(size[1]), 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, texels.data());
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prev));
        s.surfSerial = shore.getSurfSerial();
        return s.surfTexture.get();
    }
    /// Texture unit of the flow of the rivers (graphicsMod::riverFlow::Field::getTexture)
    constexpr GLenum RIVER_TEXTURE_UNIT = GL_TEXTURE6;
    /// Texture of the flow of the rivers, uploaded again when it was built anew (filtered linearly by the hardware)
    GLuint getRiverTexture(const graphicsMod::riverFlow::Field& river)
    {
        State& s = state();
        if(s.riverTexture.isValid() && s.riverSerial == river.getSerial())
            return s.riverTexture.get();
        if(!s.riverTexture.isValid())
            s.riverTexture.create();
        GLint prev = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
        glBindTexture(GL_TEXTURE_2D, s.riverTexture.get());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        const auto size = river.getTextureSize();
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(size[0]), static_cast<GLsizei>(size[1]), 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, river.getTexture().data());
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prev));
        s.riverSerial = river.getSerial();
        return s.riverTexture.get();
    }
    /// MUD_NOISE=0 of core/DevConfig hashes the streaks of the mud for every tap instead of the baked noise
    /// (comparison of cost and look)
    bool mudNoiseOff() { return !devConfig::get().mudNoise; }
    /// Texture unit of the baked noise of the mud
    constexpr GLenum MUD_NOISE_UNIT = GL_TEXTURE7;
    /// Texture unit of the ice of the floes
    constexpr GLenum FLOE_TEXTURE_UNIT = GL_TEXTURE8;
    /// Texture unit of the field of the stones at the water (water_natural stones)
    constexpr GLenum STONE_TEXTURE_UNIT = GL_TEXTURE9;
    /// Texture unit of the fetch of the wind of the whole water (water_natural calm: ponds)
    constexpr GLenum BODY_FETCH_TEXTURE_UNIT = GL_TEXTURE10;
    /// The driver has this texture unit
    bool hasTextureUnit(GLenum unit)
    {
        State& s = state();
        if(s.textureUnits < 0)
        {
            s.textureUnits = 0;
            glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS, &s.textureUnits);
        }
        return s.textureUnits > static_cast<GLint>(unit - GL_TEXTURE0);
    }
    /// The field of the stones at the water (ShoreDistance::getStoneTexture), uploaded again when the stones changed,
    /// filtered linearly by the hardware (8 bit channels each, no split values)
    GLuint getStoneTexture(const ShoreDistance& shore)
    {
        State& s = state();
        if(s.stoneTexture.isValid() && s.stoneSerial == shore.getStoneSerial())
            return s.stoneTexture.get();
        if(!s.stoneTexture.isValid())
            s.stoneTexture.create();
        GLint prev = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
        glBindTexture(GL_TEXTURE_2D, s.stoneTexture.get());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        const auto size = shore.getStoneTextureSize();
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(size[0]), static_cast<GLsizei>(size[1]), 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, shore.getStoneTexture().data());
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prev));
        s.stoneSerial = shore.getStoneSerial();
        return s.stoneTexture.get();
    }
    /// The fetch of the wind of the whole water per node (ShoreDistance::getBodyFetchTexture), uploaded again with the
    /// surf and the reach of the lakes, filtered linearly by the hardware
    GLuint getBodyFetchTexture(const ShoreDistance& shore)
    {
        State& s = state();
        if(s.bodyFetchTexture.isValid() && s.bodyFetchSerial == shore.getBodyFetchSerial())
            return s.bodyFetchTexture.get();
        if(!s.bodyFetchTexture.isValid())
            s.bodyFetchTexture.create();
        GLint prev = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
        glBindTexture(GL_TEXTURE_2D, s.bodyFetchTexture.get());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        const auto size = shore.getBodyFetchTextureSize();
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(size[0]), static_cast<GLsizei>(size[1]), 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, shore.getBodyFetchTexture().data());
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prev));
        s.bodyFetchSerial = shore.getBodyFetchSerial();
        return s.bodyFetchTexture.get();
    }
    /// Texels of the baked noise per lattice cell of the finer layer (the cells are smoothed, 8 keep the filtering
    /// error of the linear lookup below a gray level), and the most texels per axis
    constexpr unsigned MUD_NOISE_TEXELS = 8;
    constexpr unsigned MUD_NOISE_MAX = 2048;
    /// Texture with the noise of the layers 1 (red) and 2, mirrored as the shader reads it (alpha), baked again when
    /// the map period changed. 0 if there is no unit for it.
    GLuint getMudNoiseTexture(const std::array<float, 2 * NUM_WAVE_LAYERS>& cells,
                              const std::array<float, 2 * NUM_WAVE_LAYERS>& rots, std::array<unsigned, 2>& size)
    {
        if(!hasTextureUnit(MUD_NOISE_UNIT))
            return 0;
        State& s = state();
        const std::array<float, 2> base1 = {{cells[2], cells[3]}}, base2 = {{cells[4], cells[5]}};
        const std::array<float, 2> rot1 = {{rots[2], rots[3]}}, rot2 = {{rots[5], rots[4]}};
        const std::array<float, 8> key = {{base1[0], base1[1], base2[0], base2[1], rot1[0], rot1[1], rot2[0], rot2[1]}};
        const float n2 = rot2[0] * rot2[0] + rot2[1] * rot2[1];
        for(unsigned i = 0; i < 2; i++)
            size[i] =
              std::min(MUD_NOISE_MAX, static_cast<unsigned>(std::ceil(base2[i] * MUD_NOISE_TEXELS / std::sqrt(n2))));
        if(s.mudNoiseTexture.isValid() && s.mudNoiseKey == key)
            return s.mudNoiseTexture.get();
        const auto red = worldNoise::bake(base1, rot1, size[0], size[1]);
        const auto alpha = worldNoise::bake(base2, rot2, size[0], size[1]);
        std::vector<std::uint8_t> texels(2 * red.size());
        for(size_t i = 0; i < red.size(); i++)
        {
            texels[2 * i] = red[i];
            texels[2 * i + 1] = alpha[i];
        }
        if(!s.mudNoiseTexture.isValid())
            s.mudNoiseTexture.create();
        GLint prev = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
        glBindTexture(GL_TEXTURE_2D, s.mudNoiseTexture.get());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        GLint align = 4;
        glGetIntegerv(GL_UNPACK_ALIGNMENT, &align);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE8_ALPHA8, static_cast<GLsizei>(size[0]),
                     static_cast<GLsizei>(size[1]), 0, GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE, texels.data());
        glPixelStorei(GL_UNPACK_ALIGNMENT, align);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prev));
        s.mudNoiseKey = key;
        return s.mudNoiseTexture.get();
    }

    /// Floats of a coast profile in the shader: three vec4 (uCoast per kind of shore, uCoastSwamp, uCoastSnow)
    constexpr unsigned COAST_UNIFORM_FLOATS = 12;
    std::array<float, COAST_UNIFORM_FLOATS> getCoastUniform(const CoastProfile& c)
    {
        return {{c.line, c.run, c.amp, c.soft, c.wet, c.wetDark, c.film, c.scatter, c.bank, c.lip, c.foam, c.broken}};
    }
} // namespace

DrawScope::DrawScope(const graphicsMod::frame::FrameContext& context, const ShoreDistance& shore,
                     unsigned originalTexture, const std::array<float, 2>& periodPx, float shadeScale,
                     Landscape landscape, bool floes, const FloeIce* floeIce)
    : active_(false)
{
    if(!isShown(context))
        return;
    if(shore.getCornerAttributes().empty() || periodPx[0] <= 0 || periodPx[1] <= 0 || !originalTexture)
        return;
    const WaterProfile& profile = getProfile(landscape);
    // Swamp: only where the shore distance was built with it (the caller shows the swamp as water)
    const bool swamp = shore.hasSwamp() && !shore.isFloeShare() && getSwamp() > 0 && !profile.mud;
    // Ice floes drawn by the shader where the shore distance carries their share (water_floes)
    const bool floeShare = shore.hasSwamp() && shore.isFloeShare() && getFloes() > 0 && !profile.mud;
    // Surf and open sea: greenland; winter with water_surf_winter (1: the surf on the colors of the winter water,
    // 2: also the shallows and the deep sea of the open sea, 3: also the snow shores); the wasteland keeps its water
    const int surfWinter = reg::value(reg::Key::water_surf_winter);
    const bool hasSurf = landscape == Landscape::Greenland || (landscape == Landscape::Winter && surfWinter > 0);
    const unsigned surfStage = hasSurf && !profile.mud && (!floes || floeShare) ? getSurf() : 0;
    SurfStage surf = SURF_STAGES[surfStage];
    if(landscape == Landscape::Winter && surfWinter < 2)
        surf.color = 0.f;
    // Flow of the rivers (water_river, its data view): needs the position on the ground plane of the surf arrays
    const graphicsMod::riverFlow::Field* river = graphicsMod::riverFlow::isWanted() ? shore.getRiver() : nullptr;
    if(river && (river->getWidth() != shore.getWidth() || river->getHeight() != shore.getHeight()))
        river = nullptr;
    // The parts of the program: what can show with these switches in this landscape
    unsigned parts = 0;
    if(getWaves() > 0 && profile.trains > 0.f)
        parts |= PART_WAVES;
    if(getStyle() == SEA_STYLE && surf.color > 0.f)
        parts |= PART_SEA;
    if(surf.surf > 0.f || surf.spray > 0.f || surf.ripple > 0.f || surf.color > 0.f)
        parts |= PART_SURF;
    if(swamp)
        parts |= PART_SWAMP;
    if(profile.mud)
        parts |= PART_MUD;
    if(river)
        parts |= PART_RIVER;
    if(graphicsMod::shipWake::getLevel() > 0 && !profile.mud)
        parts |= PART_WAKE;
    if(floeShare)
        parts |= PART_FLOES;
    const bool snowShore =
      landscape == Landscape::Winter && surfWinter >= static_cast<int>(SNOW_SHORE_STAGE) && surf.surf > 0.f;
    if(snowShore)
        parts |= PART_SNOW;
    // (the mud of the wasteland is opaque: no ground through it, no ripple of open water)
    const NaturalCoast natural =
      profile.mud ? NaturalCoast{false, false, false, false, false, false, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f} :
                    getNaturalCoast();
    if(natural.shallows || natural.sea || natural.surf || natural.calm || natural.stones || natural.level)
        parts |= PART_NATURAL;
    const Program* prog = getProgram(parts);
    if(!prog)
        return;
    parts_ = parts;
    // (the winter with the colors of the open sea: their blue is also the base of the water and of its reflection of
    // the sky, not the near black of its texture)
    const std::array<float, 3> color =
      landscape == Landscape::Winter && surf.color > 0.f ? getSeaColors(landscape)[0] : getMeanColor(originalTexture);
    const std::array<float, 2> period = {{periodPx[0], periodPx[1] * frame::GROUND_Y_SCALE}};
    // (all motion of the profile at its speed)
    const double seconds = getTime() * profile.speed;
    std::array<float, 2 * NUM_WAVE_LAYERS> cells, rots, shifts;
    for(unsigned k = 0; k < NUM_WAVE_LAYERS; k++)
    {
        const auto c = getCells(WAVE_LAYERS[k], period);
        const auto sh = getShift(WAVE_LAYERS[k], c, period, seconds);
        cells[2 * k] = c[0];
        cells[2 * k + 1] = c[1];
        rots[2 * k] = WAVE_LAYERS[k].rotation[0];
        rots[2 * k + 1] = WAVE_LAYERS[k].rotation[1];
        shifts[2 * k] = sh[0];
        shifts[2 * k + 1] = sh[1];
    }
    glUseProgram(prog->program.get());
    glUniform2f(prog->period, period[0], period[1]);
    glUniform2fv(prog->base, NUM_WAVE_LAYERS, cells.data());
    glUniform2fv(prog->rot, NUM_WAVE_LAYERS, rots.data());
    glUniform2fv(prog->shift, NUM_WAVE_LAYERS, shifts.data());
    glUniform3f(prog->color, color[0], color[1], color[2]);
    glUniform1f(prog->shadeScale, shadeScale);
    const double flowTime = getTime() * profile.speed * profile.flow;
    glUniform1f(prog->flowPhase, getFlowPhase(flowTime));
    glUniform1f(prog->mud, profile.mud ? 1.f : 0.f);
    glUniform1f(prog->waveHeight, profile.waveHeight);
    glUniform1f(prog->foam, profile.foam);
    glUniform1f(prog->floes, floes && !profile.mud && !floeShare ? 1.f : 0.f);
    if(floeShare)
    {
        // (the floes sway with the game time: the phases wrapped here, the float of the shader stays exact)
        const double t = getTime();
        const FloeIce ice = floeIce ? *floeIce : FloeIce();
        floeBound_ = ice.texture && hasTextureUnit(FLOE_TEXTURE_UNIT);
        glUniform4f(prog->floeLook, static_cast<float>(std::fmod(t * FLOE_SWAY_RATE, math::TWO_PI)),
                    static_cast<float>(std::fmod(t * FLOE_ACROSS_RATE, math::TWO_PI)), floeBound_ ? 1.f : 0.f, 0.f);
        const FloePack pack = getFloePack();
        glUniform4f(prog->floePack, pack.on ? 1.f : 0.f, pack.from, pack.largestPx, pack.cover);
        glUniform4fv(prog->floeUv, 1, ice.uv.data());
        glUniform3fv(prog->floeTint, 1, ice.tint.data());
        glUniform3fv(prog->floeMean, 1, ice.mean.data());
        if(floeBound_)
        {
            GLint unit = GL_TEXTURE0;
            glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
            glActiveTexture(FLOE_TEXTURE_UNIT);
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevFloeTexture_);
            glBindTexture(GL_TEXTURE_2D, ice.texture);
            glActiveTexture(static_cast<GLenum>(unit));
            glUniform1i(prog->floeTexture, static_cast<GLint>(FLOE_TEXTURE_UNIT - GL_TEXTURE0));
        }
    }
    glUniform1f(prog->edge, 0.f);
    std::array<float, 4 * 3 * NUM_SHORE_KINDS> coast;
    for(unsigned k = 0; k < NUM_SHORE_KINDS; k++)
    {
        const auto values = getCoastUniform(getDrawnCoastProfile(landscape, static_cast<ShoreKind>(k)));
        std::copy(values.begin(), values.end(), coast.begin() + COAST_UNIFORM_FLOATS * k);
    }
    glUniform4fv(prog->coast, 3 * NUM_SHORE_KINDS, coast.data());
    glUniform2f(prog->iceEdge, ICE_EDGE_BIAS, ICE_NODE_RADIUS);
    std::array<float, 2 * NUM_ICE_BREAKS> breaks;
    for(unsigned k = 0; k < NUM_ICE_BREAKS; k++)
    {
        breaks[2 * k] = ICE_BREAKS[k].cellPx;
        breaks[2 * k + 1] = ICE_BREAKS[k].amp;
    }
    glUniform2fv(prog->iceBreaks, NUM_ICE_BREAKS, breaks.data());
    const SwampStyle& swampStyle = getSwampStyle(getSwamp());
    glUniform4f(prog->swamp, swamp ? 1.f : 0.f, swampStyle.waveHeight, 0.f, 0.f);
    glUniform3f(prog->swampShallow, swampStyle.shallow[0], swampStyle.shallow[1], swampStyle.shallow[2]);
    glUniform3f(prog->swampDeep, swampStyle.deep[0], swampStyle.deep[1], swampStyle.deep[2]);
    {
        const double swampSeconds = getTime() * swampStyle.speed;
        std::array<float, 2 * NUM_WAVE_LAYERS> swampShifts;
        for(unsigned k = 0; k < NUM_WAVE_LAYERS; k++)
        {
            const auto sh = getShift(WAVE_LAYERS[k], {{cells[2 * k], cells[2 * k + 1]}}, period, swampSeconds);
            swampShifts[2 * k] = sh[0];
            swampShifts[2 * k + 1] = sh[1];
        }
        glUniform2fv(prog->swampShift, NUM_WAVE_LAYERS, swampShifts.data());
        const auto values = getCoastUniform(COAST_SWAMP);
        glUniform4fv(prog->coastSwamp, 3, values.data());
    }
    if(snowShore)
    {
        glUniform4f(prog->snowShore, SNOW_SURF, SNOW_SLUSH, 0.f, 0.f);
        const auto values = getCoastUniform(COAST_SNOW);
        glUniform4fv(prog->coastSnow, 3, values.data());
    }
    // Wasteland mud: wet band at the shore and toxic events (only where the profile is mud: other landscapes keep 0)
    {
        const bool mudStage = profile.mud;
        const ToxicStage& toxic = TOXIC_STAGES[mudStage ? std::min(getToxic(), MAX_TOXIC) : 0];
        // (the time of the events modulo 4096 s in double precision: a float keeps well under a frame in it)
        const auto toxicTime = static_cast<float>(std::fmod(getTime(), 4096.));
        glUniform4f(prog->toxic, toxic.share, toxic.strength, toxic.fountain, toxicTime);
        // (water_toxic 4, 5: the living mud, prototype)
        const MudLifeStage& life = MUD_LIFE_STAGES[mudStage && getToxic() > MAX_TOXIC ? getToxic() - MAX_TOXIC : 0];
        glUniform4f(prog->mudLife, life.flow, life.crust, life.rings, toxicTime);
        // (the streaks read the baked noise: the first frame of the living mud bakes it, a few ms per million texels)
        GLuint mudNoise = 0;
        if(life.flow > 0.f && !mudNoiseOff())
        {
            std::array<unsigned, 2> size;
            mudNoise = getMudNoiseTexture(cells, rots, size);
        }
        glUniform1f(prog->mudNoiseOn, mudNoise ? 1.f : 0.f);
        if(mudNoise)
        {
            mudNoiseBound_ = true;
            GLint unit = GL_TEXTURE0;
            glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
            glActiveTexture(MUD_NOISE_UNIT);
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevMudNoiseTexture_);
            glBindTexture(GL_TEXTURE_2D, mudNoise);
            glActiveTexture(static_cast<GLenum>(unit));
            glUniform1i(prog->mudNoise, static_cast<GLint>(MUD_NOISE_UNIT - GL_TEXTURE0));
        }
        glUniform1f(prog->mudSize, toxic.size);
        const MudShoreStage& shore = MUD_SHORE_STAGES[mudStage ? getMudShore() : 0];
        glUniform3f(prog->mudShore, shore.rimOff, shore.soft, shore.clear);
        // (water_mud_bank: the line and the bank follow the surf distance, bound below also without the surf)
        const MudBank bank = mudStage ? getMudBank() : MudBank{false, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f};
        glUniform4f(prog->mudBank, bank.on ? bank.widthPx : 0.f, bank.shade, bank.rings, bank.ringSpacingPx);
        glUniform3f(prog->mudBankLook, bank.lipShare, bank.softPx, bank.vary);
    }
    glUniform4f(prog->surf, surf.surf, surf.spray, surf.ripple, surf.color);
    glUniform3fv(prog->seaColor, NUM_SEA_COLORS, getSeaColors(landscape)[0].data());
    glUniform1f(prog->surfLace, surfStage >= SURF_LACE_STAGE ? 1.f : 0.f);
    // (the winter: cold ponds and small lakes stay calm, also at rock)
    glUniform1f(prog->pondCalm, landscape == Landscape::Winter ? 1.f : 0.f);
    glUniform1f(prog->surfCycle, getFlowCycle(flowTime));
    const SwashStage& swash = SWASH_STAGES[surf.surf > 0.f ? getSwash() : 0];
    glUniform3f(prog->swashLook, swash.cover, swash.blue, swash.keep);
    const RockSurfStage& rockSurf = ROCK_SURF_STAGES[surf.surf > 0.f ? getSurfRock() : 0];
    glUniform4f(prog->surfRock, rockSurf.surf, rockSurf.burst, rockSurf.height, rockSurf.spray);
    glUniform1f(prog->swashEdge, SWASH_EDGE_STAGES[surf.surf > 0.f ? getSwashEdge() : 0]);
    glUniform1f(prog->swashFollow, surf.surf > 0.f && reg::value(reg::Key::water_swash_follow) > 0 ? 1.f : 0.f);
    glUniform1f(prog->groundY, frame::GROUND_Y_SCALE);
    // Wake of the ships (water_wake): the trails of the ships drawn lately (graphicsMod::shipWake)
    {
        static_assert(graphicsMod::shipWake::MAX_POINTS == 128, "WAKE_MAX_POINTS in the water shader");
        unsigned wakePoints = 0;
        if(graphicsMod::shipWake::getLevel() > 0 && !profile.mud)
        {
            std::array<float, 4 * graphicsMod::shipWake::MAX_POINTS> points;
            wakePoints = graphicsMod::shipWake::getPoints(points, PointF(period[0], period[1]), frame::GROUND_Y_SCALE,
                                                          gameTime::getSeconds());
            if(wakePoints > 1)
                glUniform4fv(prog->wakePts, static_cast<GLsizei>(wakePoints), points.data());
        }
        glUniform4f(prog->wake, wakePoints > 1 ? static_cast<float>(wakePoints) : 0.f, graphicsMod::shipWake::STRENGTH,
                    static_cast<float>(graphicsMod::shipWake::LIFE_S), 0.f);
    }
    glUniform1i(prog->texture, 0);
    // (the natural sea has the colors of stage 2)
    glUniform1f(prog->dark, std::min(getStyle(), 2u) * 0.5f);
    glUniform1f(prog->depth, static_cast<float>(getDepth() - MIN_DEPTH) / (MAX_DEPTH - MIN_DEPTH));
    std::array<float, 2 * NUM_TRAIN_LAYERS> trainCells, trainRots, trainShifts;
    for(unsigned k = 0; k < NUM_TRAIN_LAYERS; k++)
    {
        const auto c = getCells(getTrainLayers()[k], period);
        const auto sh = getShift(getTrainLayers()[k], c, period, seconds);
        trainCells[2 * k] = c[0];
        trainCells[2 * k + 1] = c[1];
        trainRots[2 * k] = getTrainLayers()[k].rotation[0];
        trainRots[2 * k + 1] = getTrainLayers()[k].rotation[1];
        trainShifts[2 * k] = sh[0];
        trainShifts[2 * k + 1] = sh[1];
    }
    const std::array<float, 2> trainK = getTrainK(period);
    glUniform2fv(prog->trainBase, NUM_TRAIN_LAYERS, trainCells.data());
    glUniform2fv(prog->trainRot, NUM_TRAIN_LAYERS, trainRots.data());
    glUniform2fv(prog->trainShift, NUM_TRAIN_LAYERS, trainShifts.data());
    glUniform2f(prog->trainK, trainK[0], trainK[1]);
    glUniform1f(prog->trainPhase, getTrainPhase(trainK, seconds));
    // (the swell replaces the trains)
    const bool swell = getWaves() == SWELL_WAVES;
    glUniform1f(prog->waves, swell ? 0.f : getWaves() * 0.5f * profile.trains);
    glUniform4f(prog->swell, swell ? profile.trains : 0.f, 0.f, 0.f, 0.f);
    if(swell)
    {
        const auto swellK = getSwellK(period);
        const auto swellPhases = getSwellPhases(swellK, seconds);
        const auto swellDrift = getSwellDrift(period, seconds);
        glUniform2fv(prog->swellK, NUM_SWELL_WAVES, swellK.data());
        glUniform1fv(prog->swellPhase, NUM_SWELL_WAVES, swellPhases.data());
        glUniform2f(prog->swellDrift, swellDrift[0], swellDrift[1]);
        const auto swellCapShift = getSwellCapShift(swellK, period, seconds);
        glUniform2f(prog->swellCapShift, swellCapShift[0], swellCapShift[1]);
    }
    // Natural sea: greenland only, with the colors of the open sea (water_surf 2, 3); winter and wasteland keep stage 2
    if(getStyle() == SEA_STYLE && surf.color > 0.f)
    {
        std::array<float, 2 * NUM_SEA_LAYERS> seaCells, seaRots, seaShifts;
        for(unsigned k = 0; k < NUM_SEA_LAYERS; k++)
        {
            const auto c = getCells(SEA_LAYERS[k], period);
            const auto sh = getShift(SEA_LAYERS[k], c, period, seconds);
            seaCells[2 * k] = c[0];
            seaCells[2 * k + 1] = c[1];
            seaRots[2 * k] = SEA_LAYERS[k].rotation[0];
            seaRots[2 * k + 1] = SEA_LAYERS[k].rotation[1];
            seaShifts[2 * k] = sh[0];
            seaShifts[2 * k + 1] = sh[1];
        }
        // (the ground through the shallows of the natural coast replaces the sand in front of beaches)
        glUniform4f(prog->sea, 1.f, natural.shallows ? 0.f : 1.f, 1.f, 0.f);
        glUniform2fv(prog->seaBase, NUM_SEA_LAYERS, seaCells.data());
        glUniform2fv(prog->seaRot, NUM_SEA_LAYERS, seaRots.data());
        glUniform2fv(prog->seaShift, NUM_SEA_LAYERS, seaShifts.data());
    } else
        glUniform4f(prog->sea, 0.f, 0.f, 0.f, 0.f);
    if(parts & PART_NATURAL)
    {
        glUniform4f(prog->natural, natural.shallows ? 1.f : 0.f, natural.sea ? 1.f : 0.f, natural.surf ? 1.f : 0.f,
                    landscape == Landscape::Winter ? 1.f : 0.f);
        // (calm: ponds by the fetch of the whole water, only when the driver has a unit for it; without it no pond)
        const bool body =
          natural.calm && !shore.getBodyFetchTexture().empty() && hasTextureUnit(BODY_FETCH_TEXTURE_UNIT);
        glUniform1f(prog->naturalCalm, natural.calm ? 1.f : 0.f);
        glUniform1f(prog->naturalRim, natural.calm ? natural.rim : 0.f);
        glUniform1f(prog->naturalLake, body ? natural.lake : 0.f);
        glUniform2f(prog->naturalFetch, natural.calmFetchNodes, natural.openFetchNodes);
        glUniform2f(prog->naturalLakeLog2, std::log2(std::max(natural.lakeFromNodes, 1.f)),
                    std::log2(std::max(natural.lakeFullNodes, 1.f)) + 0.01f);
        const std::array<float, 2> pace =
          natural.calm ? getNaturalCalmPace(flowTime, natural.rimPeriodS) : std::array<float, 2>{{0.f, 0.f}};
        glUniform2f(prog->naturalPace, pace[0], pace[1]);
        glUniform1f(prog->naturalLevel, natural.level && !shore.getCornerLevel().empty() ? 1.f : 0.f);
        if(body)
        {
            bodyFetchBound_ = true;
            const GLuint texture = getBodyFetchTexture(shore);
            GLint unit = GL_TEXTURE0;
            glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
            glActiveTexture(BODY_FETCH_TEXTURE_UNIT);
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevBodyFetchTexture_);
            glBindTexture(GL_TEXTURE_2D, texture);
            glActiveTexture(static_cast<GLenum>(unit));
            glUniform1i(prog->bodyFetchTexture, static_cast<GLint>(BODY_FETCH_TEXTURE_UNIT - GL_TEXTURE0));
            const auto size = shore.getBodyFetchTextureSize();
            glUniform2f(prog->bodyFetchTextureSize, static_cast<float>(size[0]), static_cast<float>(size[1]));
        } else
            glUniform2f(prog->bodyFetchTextureSize, 0.f, 0.f);
        // (the field of the stones, only when there are stones in it and the driver has a unit for it)
        const bool stones = natural.stones && !shore.getStones().empty() && hasTextureUnit(STONE_TEXTURE_UNIT);
        glUniform1f(prog->naturalStones, stones ? 1.f : 0.f);
        if(stones)
        {
            stonesBound_ = true;
            const GLuint texture = getStoneTexture(shore);
            GLint unit = GL_TEXTURE0;
            glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
            glActiveTexture(STONE_TEXTURE_UNIT);
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevStoneTexture_);
            glBindTexture(GL_TEXTURE_2D, texture);
            glActiveTexture(static_cast<GLenum>(unit));
            glUniform1i(prog->stoneTexture, static_cast<GLint>(STONE_TEXTURE_UNIT - GL_TEXTURE0));
            const auto size = shore.getStoneTextureSize();
            glUniform2f(prog->stoneTextureSize, static_cast<float>(size[0]), static_cast<float>(size[1]));
        }
    }

    // Shore distance per triangle corner on texture unit 1 from the buffer object of bindCornerArrays (the terrain
    // may use buffer objects for its other arrays: their pointers are already set, binding another buffer does not
    // change them)
    GLint prevBuffer = 0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuffer);
    const CornerLayout& corners = bindCornerArrays(shore);
    glClientActiveTexture(GL_TEXTURE1);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glTexCoordPointer(CORNER_SIZE, GL_FLOAT, CORNER_STRIDE, bufferOffset(0));
    // Share of swamp (or of the ice floes) per corner on unit 2 with the level water (without them a constant 0)
    const bool level = (parts & PART_NATURAL) != 0 && natural.level && !shore.getCornerLevel().empty();
    swampArray_ = swamp || floeShare || level;
    if(swampArray_)
    {
        RTTR_Assert(corners.swamp > 0);
        glClientActiveTexture(GL_TEXTURE2);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glTexCoordPointer(CORNER_SIZE, GL_FLOAT, CORNER_STRIDE, bufferOffset(corners.swamp));
    } else
        glMultiTexCoord4f(GL_TEXTURE2, 0.f, 0.f, 0.f, 1.f);
    // Surf per corner on unit 4 (only read by the shader while water_surf is on, the flow of the rivers is wanted or
    // the mud lies below a bank)
    const bool mudBank = profile.mud && getMudBank().on;
    if((surf.surf > 0.f || river || mudBank) && !shore.getSurfTexture().empty() && corners.surf > 0)
    {
        surfArray_ = true;
        surfOn_ = surf.surf > 0.f;
        bindSurfArrays(corners);
        const GLuint texture = getSurfTexture(shore);
        GLint unit = GL_TEXTURE0;
        glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
        glActiveTexture(SURF_TEXTURE_UNIT);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevSurfTexture_);
        glBindTexture(GL_TEXTURE_2D, texture);
        glActiveTexture(static_cast<GLenum>(unit));
        glUniform1i(prog->surfTexture, static_cast<GLint>(SURF_TEXTURE_UNIT - GL_TEXTURE0));
        const auto size = shore.getSurfTextureSize();
        glUniform2f(prog->surfTextureSize, static_cast<float>(size[0]), static_cast<float>(size[1]));
    } else
    {
        glMultiTexCoord4f(GL_TEXTURE4, 0.f, 0.f, 0.f, 1.f);
        river = nullptr;
    }
    // (no surf where the water flows: level 1 of water_river, only with the surf)
    const float riverCalm = river && surf.surf > 0.f && graphicsMod::riverFlow::getLevel() > 0 ? 1.f : 0.f;
    const float riverView = river && graphicsMod::riverFlow::isViewOn() ? 1.f : 0.f;
    glUniform2f(prog->river, riverCalm, riverView);
    // (flowing water: water_river 2, 3, with or without the surf)
    static_assert(RIVER_STAGES.size() == graphicsMod::riverFlow::MAX_LEVEL + 1, "a stage per level of water_river");
    const RiverStage& riverStage = RIVER_STAGES[river ? graphicsMod::riverFlow::getLevel() : 0];
    glUniform4f(prog->riverFlow, riverStage.flow, riverStage.white, riverStage.bank,
                riverStage.flow > 0.f ? getRiverPhase(seconds) : 0.f);
    if(river && (riverCalm > 0.f || riverView > 0.f || riverStage.flow > 0.f))
    {
        riverBound_ = true;
        const GLuint texture = getRiverTexture(*river);
        GLint unit = GL_TEXTURE0;
        glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
        glActiveTexture(RIVER_TEXTURE_UNIT);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevRiverTexture_);
        glBindTexture(GL_TEXTURE_2D, texture);
        glActiveTexture(static_cast<GLenum>(unit));
        glUniform1i(prog->riverTexture, static_cast<GLint>(RIVER_TEXTURE_UNIT - GL_TEXTURE0));
        const auto size = river->getTextureSize();
        glUniform2f(prog->riverTextureSize, static_cast<float>(size[0]), static_cast<float>(size[1]));
    }
    glClientActiveTexture(GL_TEXTURE0);
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(prevBuffer));
    active_ = true;
}

EdgeRowClamp::EdgeRowClamp()
{
    GLint unit = GL_TEXTURE0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture_);
    if(texture_ != 0)
    {
        glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, &prevWrap_);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glActiveTexture(static_cast<GLenum>(unit));
}

EdgeRowClamp::~EdgeRowClamp()
{
    if(texture_ == 0)
        return;
    GLint unit = GL_TEXTURE0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
    glActiveTexture(GL_TEXTURE0);
    GLint bound = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texture_));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, prevWrap_);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(bound));
    glActiveTexture(static_cast<GLenum>(unit));
}

void DrawScope::clampEdgeTexture()
{
    if(active_ && !edgeClamp_)
        edgeClamp_.emplace();
}

DrawScope::~DrawScope()
{
    if(!active_)
        return;
    if(swampArray_)
    {
        glClientActiveTexture(GL_TEXTURE2);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    }
    if(surfArray_)
    {
        glClientActiveTexture(GL_TEXTURE4);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        GLint unit = GL_TEXTURE0;
        glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
        glActiveTexture(SURF_TEXTURE_UNIT);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevSurfTexture_));
        glActiveTexture(static_cast<GLenum>(unit));
    }
    if(riverBound_)
    {
        GLint unit = GL_TEXTURE0;
        glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
        glActiveTexture(RIVER_TEXTURE_UNIT);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevRiverTexture_));
        glActiveTexture(static_cast<GLenum>(unit));
    }
    if(stonesBound_)
    {
        GLint unit = GL_TEXTURE0;
        glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
        glActiveTexture(STONE_TEXTURE_UNIT);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevStoneTexture_));
        glActiveTexture(static_cast<GLenum>(unit));
    }
    if(bodyFetchBound_)
    {
        GLint unit = GL_TEXTURE0;
        glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
        glActiveTexture(BODY_FETCH_TEXTURE_UNIT);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevBodyFetchTexture_));
        glActiveTexture(static_cast<GLenum>(unit));
    }
    if(mudNoiseBound_)
    {
        GLint unit = GL_TEXTURE0;
        glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
        glActiveTexture(MUD_NOISE_UNIT);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevMudNoiseTexture_));
        glActiveTexture(static_cast<GLenum>(unit));
    }
    if(floeBound_)
    {
        GLint unit = GL_TEXTURE0;
        glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
        glActiveTexture(FLOE_TEXTURE_UNIT);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevFloeTexture_));
        glActiveTexture(static_cast<GLenum>(unit));
    }
    glClientActiveTexture(GL_TEXTURE1);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glClientActiveTexture(GL_TEXTURE0);
    glUseProgram(0);
}

void DrawScope::drawShoreEdge(const std::vector<ShoreEdgeVertex>& vertices, bool swash) const
{
    if(!active_ || vertices.empty())
        return;
    GLint prevBuffer = 0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuffer);
    const ShoreEdgeVertex* data = vertices.data();
    // (the vertices in one copy in a buffer object, see streamArrays)
    const graphicsMod::streamArrays::Upload stream(data, vertices.size() * sizeof(ShoreEdgeVertex));
    drawShoreEdgeArrays(static_cast<const char*>(stream.at(data)), swash,
                        [&] { glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size())); });
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(prevBuffer));
}

void DrawScope::drawShoreEdge(unsigned buffer, const std::vector<int>& firsts, const std::vector<int>& counts,
                              bool swash) const
{
    if(!active_ || firsts.empty() || !buffer)
        return;
    GLint prevBuffer = 0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    drawShoreEdgeArrays(nullptr, swash, [&] {
        graphicsMod::streamArrays::multiDraw(GL_TRIANGLES, firsts.data(), counts.data(),
                                             static_cast<int>(firsts.size()));
    });
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(prevBuffer));
}

template<class T_Draw>
void DrawScope::drawShoreEdgeArrays(const char* base, bool swash, const T_Draw& draw) const
{
    const Program& prog = state().progs.at(parts_);
    glUniform1f(prog.edge, swash ? 2.f : 1.f);
    const GLsizei stride = sizeof(ShoreEdgeVertex);
    // (a member of the first vertex: its address in the client array or its offset in the bound buffer object)
    const auto at = [base](std::size_t member) {
        return reinterpret_cast<const void*>(reinterpret_cast<std::uintptr_t>(base) + member);
    };
    glVertexPointer(2, GL_FLOAT, stride, at(offsetof(ShoreEdgeVertex, x)));
    glColorPointer(4, GL_FLOAT, stride, at(offsetof(ShoreEdgeVertex, r)));
    glTexCoordPointer(4, GL_FLOAT, stride, at(offsetof(ShoreEdgeVertex, ice)));
    glClientActiveTexture(GL_TEXTURE1);
    glTexCoordPointer(4, GL_FLOAT, stride, at(offsetof(ShoreEdgeVertex, shore)));
    glClientActiveTexture(GL_TEXTURE2);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glTexCoordPointer(4, GL_FLOAT, stride, at(offsetof(ShoreEdgeVertex, value)));
    glClientActiveTexture(GL_TEXTURE3);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glTexCoordPointer(4, GL_FLOAT, stride, at(offsetof(ShoreEdgeVertex, rays0)));
    if(surfArray_)
    {
        glClientActiveTexture(GL_TEXTURE4);
        glTexCoordPointer(4, GL_FLOAT, stride, at(offsetof(ShoreEdgeVertex, surfSand)));
        glClientActiveTexture(GL_TEXTURE3);
    }
    draw();
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    if(surfArray_)
    {
        // (the triangles of the terrain drawn afterwards read the surf of the shore distance again)
        glBindBuffer(GL_ARRAY_BUFFER, state().cornerBuffer.get());
        bindSurfArrays(state().cornerLayout);
    }
    glClientActiveTexture(GL_TEXTURE2);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glClientActiveTexture(GL_TEXTURE0);
    glUniform1f(prog.edge, 0.f);
}

} // namespace graphicsMod::waterSurface
