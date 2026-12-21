// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "LavaSurface.h"
#include "CaptureMask.h"
#include "GameTime.h"
#include "Register.h"
#include "TerrainDetailBase.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/core/TriangleBorder.h"
#include "graphicsMod/core/WorldNoise.h"
#include "graphicsMod/frame/FrameContext.h"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>
#include <deque>
#include <stdexcept>
#include <string>

namespace graphicsMod::lavaSurface {
namespace reg = graphicsMod::reg;

namespace {
    // GLSL 1.20 with the fixed function inputs, so the terrain renderer keeps its vertex arrays.
    const graphicsMod::glsl::Source VERTEX_SHADER("terrain/LavaSurface.vert.glsl");

    // Noise layers: 0 hot streams (large, drifting slowly, their derivative a slight wobble), 1 grain of charred
    // ground, 2 still noise (phases of pulse and flow, width of the seam, its derivative warps the plates). Positions
    // are ground pixels (y times uGroundY), all fixed to the world and wrapping with the map (graphicsMod/WorldNoise).
    // worldNoise::getGlsl() goes after line 1
    const graphicsMod::glsl::Source FRAGMENT_SHADER("terrain/LavaSurface.frag.glsl");

    struct NoiseLayer
    {
        float cellSize;                ///< size of a noise cell in ground pixels
        std::array<float, 2> motion;   ///< drift in ground pixels per second (profile speed 1)
        std::array<float, 2> rotation; ///< rotation (p, q) of the lattice (worldNoise)
    };
    constexpr unsigned NUM_LAYERS = 3;
    // BEGIN LAVA NOISE LAYERS (parsed by external benchmarks)
    // Lattices rotated by 26.6, 33.7 and 18.4 degrees: no common axis
    const std::array<NoiseLayer, NUM_LAYERS> LAYERS = {{
      {230.f, {{1.6f, -0.9f}}, {{1.f, 2.f}}},
      {9.f, {{0.f, 0.f}}, {{2.f, 3.f}}},
      {55.f, {{0.f, 0.f}}, {{1.f, 3.f}}},
    }};
    /// Size of the table of random values in texels (square, RANDOM_SIZE in the shader)
    constexpr unsigned RANDOM_SIZE = 256;
    /// Size of the plates of the crust in ground pixels (about half a node)
    constexpr float CRUST_PX = 34.f;
    // END LAVA NOISE LAYERS
    /// Detail of the rock (basalt look): a repeating texture of DETAIL_SIZE texels square over DETAIL_TILE_PX ground
    /// pixels (a texel about a ground pixel, the size of the finest grain at the usual zoom 2 to 3), mipmapped so it
    /// fades when zoomed out. Channels: a noise of cells of about DETAIL_NOISE_PX, its derivative along x and y per
    /// texel (so the shader lights the relief without derivatives of filtered 8 bit values, which show as contour
    /// lines), and the distance to the small cracks of DETAIL_CRACK_CELLS cells across the texture.
    constexpr unsigned DETAIL_SIZE = 256;
    constexpr float DETAIL_TILE_PX = 256.f;
    constexpr float DETAIL_NOISE_PX = 12.f;
    constexpr unsigned DETAIL_CRACK_CELLS = 16;
    /// Largest derivative of the noise per texel kept in the texture (DETAIL_SLOPE_RANGE in the shader)
    constexpr float DETAIL_SLOPE_RANGE = 0.5f;
    /// Lattice rotation of the noise of the detail: no common axis with the noise layers
    constexpr std::array<float, 2> DETAIL_ROT = {{3.f, 2.f}};
    /// Flow of the lava without a rim nearby: a slow constant drift (the middle of a lake creeps too)
    constexpr std::array<float, 2> DRIFT = {{0.26f, 0.15f}};

    struct Program
    {
        gl::Program program;
        GLint period = -1, base = -1, rot = -1, shift = -1, shadeScale = -1, groundY = -1, texture = -1, texel = -1;
        GLint stones = -1, seam = -1, profile = -1, flow = -1, pulse = -1, crustCells = -1, rim = -1, rimBreaks = -1;
        GLint seamWidth = -1, rimReach = -1, cells = -1, random = -1, ash = -1, rimLook = -1, bright = -1;
        GLint rimSoft = -1, sear = -1, stoneTone = -1, stoneHdUv = -1, detail = -1, detailTiles = -1;
    };
    /// Texture units of the random values of the plates and of the table of random values (breaks of the rim, embers)
    constexpr GLenum CELL_UNIT = GL_TEXTURE3;
    constexpr GLenum RANDOM_UNIT = GL_TEXTURE4;
    constexpr GLenum DETAIL_UNIT = GL_TEXTURE5;

    struct State
    {
        std::string error;
        /// Program of each look
        std::array<Program, MAX_LOOK + 1> progs;
        /// Texture of the random values of the cells of the plates (getCellRandom), for this many cells
        gl::Texture cellTexture;
        std::array<unsigned, 2> cellSize = {{0, 0}};
        /// Table of random values (RANDOM_SIZE texels square)
        gl::Texture randomTexture;
        /// Detail of the rock (basalt look)
        gl::Texture detailTexture;
    };
    void releaseGl(bool /*contextCurrent*/);
    State& state()
    {
        static State s;
        static const bool registered = (graphicsMod::glContext::addReleaser(releaseGl), true);
        (void)registered;
        return s;
    }
    /// The GL context goes away: delete the program (if it is still current) and create it again on the next use
    void releaseGl(bool /*contextCurrent*/)
    {
        State& s = state();
        s.randomTexture.reset();
        s.detailTexture.reset();
        for(Program& p : s.progs)
            p = Program{};
        s.cellTexture.reset();
        s.cellSize = {{0, 0}};
    }

    /// Program of the current look for the current GL context, created on first use. nullptr if the driver lacks
    /// something.
    const Program* getProgram()
    {
        State& s = state();
        const unsigned look = getLook();
        Program& p = s.progs[look];
        if(p.program.isValid() || reg::isFailed(reg::Key::lava))
            return p.program.isValid() ? &p : nullptr;
        try
        {
            graphicsMod::fallback::require(glCreateShader && glUseProgram && glClientActiveTexture,
                                           "OpenGL shaders (2.0) are not available");
            p.program =
              graphicsMod::glProgram::build(getVertexShader(), getFragmentShader(look), "lava shader (vertex)",
                                            "lava shader (fragment)", "lava shader (link)");
            const GLuint program = p.program.get();
            p.period = glGetUniformLocation(program, "uPeriod");
            p.base = glGetUniformLocation(program, "uBase");
            p.rot = glGetUniformLocation(program, "uRot");
            p.shift = glGetUniformLocation(program, "uShift");
            p.shadeScale = glGetUniformLocation(program, "uShadeScale");
            p.groundY = glGetUniformLocation(program, "uGroundY");
            p.texture = glGetUniformLocation(program, "uTexture");
            p.texel = glGetUniformLocation(program, "uTexel");
            p.stones = glGetUniformLocation(program, "uStones");
            p.stoneTone = glGetUniformLocation(program, "uStoneTone");
            p.stoneHdUv = glGetUniformLocation(program, "uStoneHdUv");
            p.seam = glGetUniformLocation(program, "uSeam");
            p.profile = glGetUniformLocation(program, "uProfile");
            p.flow = glGetUniformLocation(program, "uFlow");
            p.pulse = glGetUniformLocation(program, "uPulse");
            p.crustCells = glGetUniformLocation(program, "uCrustCells");
            p.rim = glGetUniformLocation(program, "uRim");
            p.rimBreaks = glGetUniformLocation(program, "uRimBreaks");
            p.seamWidth = glGetUniformLocation(program, "uSeamWidth");
            p.rimReach = glGetUniformLocation(program, "uRimReach");
            p.cells = glGetUniformLocation(program, "uCells");
            p.random = glGetUniformLocation(program, "uRandom");
            p.ash = glGetUniformLocation(program, "uAsh");
            p.rimLook = glGetUniformLocation(program, "uRimLook");
            p.bright = glGetUniformLocation(program, "uBright");
            p.rimSoft = glGetUniformLocation(program, "uRimSoft");
            p.sear = glGetUniformLocation(program, "uSear");
            p.detail = glGetUniformLocation(program, "uDetail");
            p.detailTiles = glGetUniformLocation(program, "uDetailTiles");
            LOG.write("Lava surface shader ready\n");
        } catch(const std::exception& e)
        {
            reg::fail(reg::Key::lava, e.what());
            s.error = e.what();
            LOG.write("Lava surface shader is not available, drawing the original lava: %1%\n") % s.error;
            return nullptr;
        }
        return &p;
    }

    /// Number of plates of the crust across the map (a whole number, so they wrap with it)
    std::array<unsigned, 2> getCrustCells(const std::array<float, 2>& period)
    {
        return {{static_cast<unsigned>(std::max(1.f, std::round(period[0] / CRUST_PX))),
                 static_cast<unsigned>(std::max(1.f, std::round(period[1] / CRUST_PX)))}};
    }

    /// Fill a texture of random values (nearest, repeated) of the given size, 4 values per texel
    void fillRandomTexture(gl::Texture& texture, const std::array<unsigned, 2>& size, bool fourth)
    {
        std::vector<uint8_t> data(static_cast<size_t>(size[0]) * size[1] * 4);
        const auto toByte = [](float v) { return static_cast<uint8_t>(std::lround(std::clamp(v, 0.f, 1.f) * 255.f)); };
        for(unsigned y = 0; y < size[1]; y++)
        {
            for(unsigned x = 0; x < size[0]; x++)
            {
                // (the table: other cells of the same generator for independent values)
                const std::array<float, 3> r = fourth ? getCellRandom(x, y + 300) : getCellRandom(x, y);
                uint8_t* px = &data[(static_cast<size_t>(y) * size[0] + x) * 4];
                for(unsigned k = 0; k < 3; k++)
                    px[k] = toByte(r[k]);
                px[3] = fourth ? toByte(getCellRandom(x + 300, y)[0]) : 255;
            }
        }
        if(!texture.isValid())
            texture.create();
        GLint prev = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
        glBindTexture(GL_TEXTURE_2D, texture.get());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(size[0]), static_cast<GLsizei>(size[1]), 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, data.data());
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prev));
    }

    /// Texture of the random values of the plates for this many cells, created when the size changes (a new map)
    GLuint getCellTexture(const std::array<unsigned, 2>& cells)
    {
        State& s = state();
        if(!s.cellTexture.isValid() || s.cellSize != cells)
        {
            fillRandomTexture(s.cellTexture, cells, false);
            s.cellSize = cells;
        }
        return s.cellTexture.get();
    }

    /// Table of random values, created once per GL context
    GLuint getRandomTexture()
    {
        State& s = state();
        if(!s.randomTexture.isValid())
            fillRandomTexture(s.randomTexture, {{RANDOM_SIZE, RANDOM_SIZE}}, true);
        return s.randomTexture.get();
    }

    /// The noise of the detail over the texture (0..1 for -BAKE_RANGE..BAKE_RANGE) and its derivatives along x and
    /// y per texel (0..1 for -DETAIL_SLOPE_RANGE..DETAIL_SLOPE_RANGE), from the noise itself at half a texel around
    /// each texel
    std::array<std::vector<float>, 3> bakeDetailNoise()
    {
        const std::array<float, 2> tile = {{DETAIL_TILE_PX, DETAIL_TILE_PX}};
        const std::array<float, 2> base = worldNoise::getBase(DETAIL_NOISE_PX, DETAIL_ROT, tile);
        const auto at = [&](float x, float y) {
            const auto size = static_cast<float>(DETAIL_SIZE);
            return worldNoise::evaluate({{x / size * base[0], y / size * base[1]}}, base, DETAIL_ROT);
        };
        const auto toUnit = [](float v, float range) { return std::clamp(0.5f + (0.5f * v / range), 0.f, 1.f); };
        std::array<std::vector<float>, 3> out;
        for(auto& channel : out)
            channel.resize(static_cast<size_t>(DETAIL_SIZE) * DETAIL_SIZE);
        for(unsigned y = 0; y < DETAIL_SIZE; y++)
        {
            for(unsigned x = 0; x < DETAIL_SIZE; x++)
            {
                const float cx = static_cast<float>(x) + 0.5f, cy = static_cast<float>(y) + 0.5f;
                const size_t i = (static_cast<size_t>(y) * DETAIL_SIZE) + x;
                out[0][i] = toUnit(at(cx, cy), worldNoise::BAKE_RANGE);
                out[1][i] = toUnit(at(cx + 0.5f, cy) - at(cx - 0.5f, cy), DETAIL_SLOPE_RANGE);
                out[2][i] = toUnit(at(cx, cy + 0.5f) - at(cx, cy - 0.5f), DETAIL_SLOPE_RANGE);
            }
        }
        return out;
    }

    /// Small cracks of the detail: per texel the distance to the nearest border between two cells of a jittered
    /// lattice wrapped to the texture (second minus first distance in cells, up to 0.5, as 0..1)
    std::vector<float> bakeDetailCracks()
    {
        const math::GridHash hash(math::HASH_KEYS_C);
        constexpr unsigned n = DETAIL_CRACK_CELLS;
        constexpr float cellsPerTexel = static_cast<float>(n) / static_cast<float>(DETAIL_SIZE);
        std::vector<float> out(static_cast<size_t>(DETAIL_SIZE) * DETAIL_SIZE);
        for(unsigned y = 0; y < DETAIL_SIZE; y++)
        {
            for(unsigned x = 0; x < DETAIL_SIZE; x++)
            {
                const float qx = (static_cast<float>(x) + 0.5f) * cellsPerTexel;
                const float qy = (static_cast<float>(y) + 0.5f) * cellsPerTexel;
                const auto ix = static_cast<int>(std::floor(qx));
                const auto iy = static_cast<int>(std::floor(qy));
                float d1 = 9.f, d2 = 9.f;
                for(int oy = -1; oy <= 1; oy++)
                {
                    for(int ox = -1; ox <= 1; ox++)
                    {
                        const unsigned cx = math::wrapIndex(ix + ox, n), cy = math::wrapIndex(iy + oy, n);
                        const float px = static_cast<float>(ix + ox) + 0.1f + (0.8f * hash.unit(cx, cy, 0));
                        const float py = static_cast<float>(iy + oy) + 0.1f + (0.8f * hash.unit(cx, cy, 1));
                        const float d = std::hypot(px - qx, py - qy);
                        d2 = std::min(d2, std::max(d1, d));
                        d1 = std::min(d1, d);
                    }
                }
                out[(static_cast<size_t>(y) * DETAIL_SIZE) + x] = std::min(d2 - d1, 0.5f) * 2.f;
            }
        }
        return out;
    }

    /// Texture of the detail of the rock, created once per GL context
    GLuint getDetailTexture()
    {
        State& s = state();
        if(s.detailTexture.isValid())
            return s.detailTexture.get();
        auto noise = bakeDetailNoise();
        const auto levels = terrainDetail::makeMipmaps(
          {{std::move(noise[0]), std::move(noise[1]), std::move(noise[2]), bakeDetailCracks()}}, DETAIL_SIZE);
        s.detailTexture.create();
        GLint prev = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
        glBindTexture(GL_TEXTURE_2D, s.detailTexture.get());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(levels.size() - 1));
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        for(unsigned l = 0; l < levels.size(); l++)
        {
            const auto size = static_cast<GLsizei>(std::max(DETAIL_SIZE >> l, 1u));
            glTexImage2D(GL_TEXTURE_2D, static_cast<GLint>(l), GL_RGBA8, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                         levels[l].data());
        }
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prev));
        return s.detailTexture.get();
    }

    /// Binds a texture on a unit, returns the texture bound there before (the active unit stays)
    GLint bindOnUnit(GLenum target, GLuint texture)
    {
        GLint unit = GL_TEXTURE0, prev = 0;
        glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
        glActiveTexture(target);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
        glBindTexture(GL_TEXTURE_2D, texture);
        glActiveTexture(static_cast<GLenum>(unit));
        return prev;
    }

    /// Texel size of a texture in texture coordinates
    std::array<float, 2> getTexel(unsigned texture)
    {
        GLint prevTexture = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTexture);
        glBindTexture(GL_TEXTURE_2D, texture);
        GLint width = 0, height = 0;
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &height);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevTexture));
        return {{1.f / static_cast<float>(std::max(width, 1)), 1.f / static_cast<float>(std::max(height, 1))}};
    }

    /// Wrap-around index of the neighbour node in the direction of a ray: 0 E, 1 SE, 2 SW, 3 W, 4 NW, 5 NE (RttR's
    /// Direction turned by half a turn)
    unsigned rayNeighbour(unsigned x, unsigned y, unsigned ray, unsigned w, unsigned h)
    {
        return math::neighbourIndex(x, y, (ray + 3u) % 6u, w, h);
    }

    /// The 6 triangles around node (x, y) in the order of the sectors between the directions of the rays: (node, south
    /// east, east), (node, south west, south east), the second of the west node, the first and second of the north
    /// west node, the first of the north east node
    std::array<unsigned, 6> around(unsigned x, unsigned y, unsigned w, unsigned h)
    {
        const unsigned node = y * w + x;
        const unsigned west = rayNeighbour(x, y, 3, w, h), nw = rayNeighbour(x, y, 4, w, h),
                       ne = rayNeighbour(x, y, 5, w, h);
        return {{node * 2 + 1, node * 2, west * 2 + 1, nw * 2, nw * 2 + 1, ne * 2}};
    }

    /// Corner nodes of triangle t: 2 i (node, south west, south east), 2 i + 1 (node, south east, east)
    std::array<unsigned, 3> corners(unsigned triangle, unsigned w, unsigned h)
    {
        const unsigned node = triangle / 2;
        const unsigned x = node % w, y = node / w;
        if(triangle % 2u == 0)
            return {{node, rayNeighbour(x, y, 2, w, h), rayNeighbour(x, y, 1, w, h)}};
        return {{node, rayNeighbour(x, y, 1, w, h), rayNeighbour(x, y, 0, w, h)}};
    }

    std::array<float, 2> getCells(const NoiseLayer& layer, const std::array<float, 2>& period)
    {
        return worldNoise::getBase(layer.cellSize, layer.rotation, period);
    }

    /// Offset of a layer in base units at the given time, kept within [0, cells) with double precision
    std::array<float, 2> getShift(const NoiseLayer& layer, const std::array<float, 2>& cells,
                                  const std::array<float, 2>& period, double seconds)
    {
        std::array<float, 2> shift;
        for(unsigned i = 0; i < 2; i++)
        {
            double v = std::fmod(-static_cast<double>(layer.motion[i]) * seconds / period[i] * cells[i], cells[i]);
            if(v < 0)
                v += cells[i];
            shift[i] = static_cast<float>(v);
        }
        return shift;
    }

    /// Profile of a landscape with the factors of the current style
    struct Effective
    {
        float crust, heat, glow, pulse;
        double speed;
    };
    Effective getEffective(Landscape landscape)
    {
        const LavaProfile& p = getProfile(landscape);
        const StyleFactors f = getStyleFactors(getStyle());
        return {std::clamp(p.crust * f.crust, 0.f, 1.f), p.heat, p.glow * f.glow, p.pulse, p.speed * f.speed};
    }

    /// Uniforms shared by the lava and the seam
    void setUniforms(const Program& prog, const std::array<float, 2>& periodPx, float shadeScale, Landscape landscape)
    {
        const std::array<float, 2> period = {{periodPx[0], periodPx[1] * frame::GROUND_Y_SCALE}};
        const Effective e = getEffective(landscape);
        const double seconds = getTime() * e.speed;
        std::array<float, 2 * NUM_LAYERS> cells, rots, shifts;
        for(unsigned k = 0; k < NUM_LAYERS; k++)
        {
            const auto c = getCells(LAYERS[k], period);
            const auto sh = getShift(LAYERS[k], c, period, seconds);
            cells[2 * k] = c[0];
            cells[2 * k + 1] = c[1];
            rots[2 * k] = LAYERS[k].rotation[0];
            rots[2 * k + 1] = LAYERS[k].rotation[1];
            shifts[2 * k] = sh[0];
            shifts[2 * k + 1] = sh[1];
        }
        glUseProgram(prog.program.get());
        glUniform2f(prog.period, period[0], period[1]);
        glUniform2fv(prog.base, NUM_LAYERS, cells.data());
        glUniform2fv(prog.rot, NUM_LAYERS, rots.data());
        glUniform2fv(prog.shift, NUM_LAYERS, shifts.data());
        glUniform1f(prog.shadeScale, shadeScale);
        glUniform1f(prog.groundY, frame::GROUND_Y_SCALE);
        glUniform1i(prog.texture, 0);
        glUniform4f(prog.profile, e.crust, e.heat, e.glow, e.pulse);
        glUniform2f(prog.flow, getPhase(seconds, FLOW_CYCLE_S), static_cast<float>(FLOW_PX * FLOW_CYCLE_S));
        glUniform1f(prog.pulse, getPhase(seconds, PULSE_PERIOD_S));
        const std::array<unsigned, 2> crustCells = getCrustCells(period);
        glUniform2f(prog.crustCells, static_cast<float>(crustCells[0]), static_cast<float>(crustCells[1]));
        glUniform1i(prog.cells, static_cast<GLint>(CELL_UNIT - GL_TEXTURE0));
        glUniform1i(prog.random, static_cast<GLint>(RANDOM_UNIT - GL_TEXTURE0));
        const RimLook& rim = getRimLook(landscape);
        glUniform3f(prog.ash, rim.ash[0], rim.ash[1], rim.ash[2]);
        glUniform4f(prog.rimLook, rim.fade, rim.wander, rim.farFade, rim.seamWidth);
        glUniform1f(prog.rimSoft, getRim() >= RIM_SOFT ? 1.f : 0.f);
        glUniform4f(prog.sear, rim.sear[0], rim.sear[1], rim.sear[2], rim.lip);
        const std::array<float, 2> bright = getBrightFactors(getBright());
        glUniform2f(prog.bright, bright[0], bright[1]);
        glUniform2f(prog.rim, RIM_BIAS, NODE_KEEP_RADIUS);
        std::array<float, 2 * NUM_RIM_BREAKS> breaks;
        for(unsigned k = 0; k < NUM_RIM_BREAKS; k++)
        {
            breaks[2 * k] = RIM_BREAKS[k].cellPx;
            breaks[2 * k + 1] = RIM_BREAKS[k].amp * getRimBreakScale();
        }
        glUniform2fv(prog.rimBreaks, NUM_RIM_BREAKS, breaks.data());
        glUniform1f(prog.seamWidth, SEAM_NODES);
        glUniform1f(prog.rimReach, getRimReach());
        glUniform1f(prog.stones, 0.f);
        glUniform1f(prog.seam, 0.f);
        if(prog.detail >= 0)
        {
            // (an even number of repeats across the map, so the detail wraps with it also at half the scale)
            const auto tiles = [](float px) { return 2.f * std::max(1.f, std::round(px / (2.f * DETAIL_TILE_PX))); };
            glUniform1i(prog.detail, static_cast<GLint>(DETAIL_UNIT - GL_TEXTURE0));
            glUniform2f(prog.detailTiles, tiles(period[0]), tiles(period[1]));
        }
    }
} // namespace

void setEnabled(bool enabled)
{
    reg::set(reg::Key::lava, enabled ? 1 : 0);
}

bool isEnabled()
{
    return (reg::value(reg::Key::lava) != 0);
}

static_assert(static_cast<int>(MAX_STYLE) == reg::entry(reg::Key::lava_style).maxValue);
void setStyle(unsigned style)
{
    reg::set(reg::Key::lava_style, static_cast<int>(std::min(style, MAX_STYLE)));
}

unsigned getStyle()
{
    return static_cast<unsigned>(reg::value(reg::Key::lava_style));
}

static_assert(static_cast<int>(MAX_BRIGHT) == reg::entry(reg::Key::lava_bright).maxValue);
void setBright(unsigned bright)
{
    reg::set(reg::Key::lava_bright, static_cast<int>(std::min(bright, MAX_BRIGHT)));
}

unsigned getBright()
{
    return static_cast<unsigned>(reg::value(reg::Key::lava_bright));
}

static_assert(static_cast<int>(MAX_RIM) == reg::entry(reg::Key::lava_rim).maxValue);
void setRim(unsigned rim)
{
    reg::set(reg::Key::lava_rim, static_cast<int>(std::min(rim, MAX_RIM)));
}

unsigned getRim()
{
    return static_cast<unsigned>(reg::value(reg::Key::lava_rim));
}

unsigned getLook()
{
    // The switch is looked up by its key, without it the basalt look
    static const reg::Entry* const entry = reg::find("lava_look");
    return entry ? std::min(static_cast<unsigned>(reg::value(reg::keyOf(*entry))), MAX_LOOK) : LOOK_BASALT;
}

std::array<float, 2> getBrightFactors(unsigned bright)
{
    switch(std::min(bright, MAX_BRIGHT))
    {
        case 1: return {{1.45f, 1.1f}};
        case 2: return {{1.9f, 1.2f}};
        default: return {{1.f, 1.f}};
    }
}

bool isAvailable()
{
#ifdef RTTR_LAVA_SHADER
    return true;
#else
    return false;
#endif
}

bool isShown(const graphicsMod::frame::FrameContext& context)
{
    return isAvailable() && (reg::value(reg::Key::lava) != 0) && !reg::isFailed(reg::Key::lava)
           && context.isLookActive() && !captureMask::isActive();
}

float getBorderSignedDistance(bool secondTriangle, bool lava, const std::array<unsigned, 3>& rays,
                              const std::array<float, 3>& bary)
{
    return triangleBorder::getSignedDistance(secondTriangle, lava, rays, bary, NODE_KEEP_RADIUS);
}

float getRimBreakScale()
{
    return getRim() >= RIM_SOFT ? RIM_SOFT_BREAK_SCALE : 1.f;
}

float getRimReach()
{
    float reach = RIM_BIAS;
    for(const RimBreak& b : RIM_BREAKS)
        reach += b.amp * getRimBreakScale();
    // (the fine and the coarse wander of the soft border, see the shader)
    // (the molten edge may not wander deeper into the lava than the triangles with a border nearby reach: the distance
    // to the border is known up to about 0.87 nodes, then the cooling crust of 0.5 must still fit)
    return reach + (getRim() >= RIM_SOFT ? 0.14f : 0.f);
}

void LavaField::build(unsigned width, unsigned height, const std::vector<Kind>& kind,
                      const std::vector<std::array<float, 3>>& groundColor)
{
    if(kind.size() != 2u * width * height)
        throw std::invalid_argument("LavaField: need 2 triangles per node");
    if(!groundColor.empty() && groundColor.size() != kind.size())
        throw std::invalid_argument("LavaField: need a ground color per triangle");
    width_ = width;
    height_ = height;
    const unsigned numNodes = width * height;
    std::vector<bool> isLava(kind.size()), isPlain(kind.size());
    hasLava_ = false;
    for(unsigned t = 0; t < kind.size(); t++)
    {
        isLava[t] = kind[t] == Kind::Lava || kind[t] == Kind::Stones;
        isPlain[t] = kind[t] == Kind::Lava;
        hasLava_ = hasLava_ || isLava[t];
    }
    depth_.assign(numNodes, 0.f);
    flow_.assign(numNodes * 2, 0.f);
    rays_.assign(numNodes, 0);
    plainRays_.assign(numNodes, 0);
    lavaShare_.assign(numNodes, 0.f);
    stoneShare_.assign(numNodes, 0.f);
    groundColor_.assign(numNodes * 4, 0.f);
    attributes_.clear();
    seam_.clear();
    // (without nodes there is no lava, the size checks only make that visible to the static analyzer)
    if(!hasLava_ || width == 0 || height == 0)
        return;

    // Shares and rays per node, depth: breadth first from the nodes touching ground
    std::vector<unsigned> steps(numNodes, MAX_DEPTH);
    std::deque<unsigned> front;
    for(unsigned y = 0; y < height; y++)
    {
        for(unsigned x = 0; x < width; x++)
        {
            const unsigned i = y * width + x;
            unsigned lava = 0, stones = 0;
            for(const unsigned t : around(x, y, width, height))
            {
                lava += isLava[t] ? 1u : 0u;
                stones += kind[t] == Kind::Stones ? 1u : 0u;
            }
            lavaShare_[i] = lava / 6.f;
            if(!groundColor.empty())
            {
                // (mean color of the ground triangles around the node: the rim of the lava is made from it)
                unsigned n = 0;
                for(const unsigned t : around(x, y, width, height))
                {
                    // (a negative color: ground whose color is not known)
                    if(kind[t] != Kind::Ground || groundColor[t][0] < 0.f)
                        continue;
                    for(unsigned c = 0; c < 3; c++)
                        groundColor_[i * 4 + c] += groundColor[t][c];
                    n++;
                }
                if(n)
                {
                    for(unsigned c = 0; c < 3; c++)
                        groundColor_[i * 4 + c] /= static_cast<float>(n);
                    groundColor_[i * 4 + 3] = 1.f;
                }
            }
            stoneShare_[i] = lava ? static_cast<float>(stones) / static_cast<float>(lava) : 0.f;
            rays_[i] = static_cast<uint8_t>(triangleBorder::getRays(width, height, isLava, x, y));
            // (an edge is a border of plain lava where lava meets non-lava and plain lava meets anything else)
            plainRays_[i] = static_cast<uint8_t>(rays_[i] & triangleBorder::getRays(width, height, isPlain, x, y));
            if(lava < 6u)
            {
                steps[i] = 0;
                front.push_back(i);
            }
        }
    }
    while(!front.empty())
    {
        const unsigned i = front.front();
        front.pop_front();
        if(steps[i] + 1 >= MAX_DEPTH)
            continue;
        for(unsigned dir = 0; dir < NUM_NODE_DIRECTIONS; dir++)
        {
            const unsigned n = rayNeighbour(i % width, i / width, dir, width, height);
            if(steps[n] > steps[i] + 1)
            {
                steps[n] = steps[i] + 1;
                front.push_back(n);
            }
        }
    }
    for(unsigned i = 0; i < numNodes; i++)
        depth_[i] = static_cast<float>(steps[i]);
    // Color of the ground into the lava: nodes without ground around them take the mean of their known neighbours,
    // round by round (the corners of the lava triangles at the rim get the ground next to them)
    for(unsigned round = 0; round < GROUND_ROUNDS && !groundColor.empty(); round++)
    {
        std::vector<float> next = groundColor_;
        bool changed = false;
        for(unsigned i = 0; i < numNodes; i++)
        {
            if(groundColor_[i * 4 + 3] > 0.f)
                continue;
            std::array<float, 3> sum = {{0.f, 0.f, 0.f}};
            unsigned n = 0;
            for(unsigned dir = 0; dir < NUM_NODE_DIRECTIONS; dir++)
            {
                const unsigned nb = rayNeighbour(i % width, i / width, dir, width, height);
                if(groundColor_[nb * 4 + 3] <= 0.f)
                    continue;
                for(unsigned c = 0; c < 3; c++)
                    sum[c] += groundColor_[nb * 4 + c];
                n++;
            }
            if(!n)
                continue;
            for(unsigned c = 0; c < 3; c++)
                next[i * 4 + c] = sum[c] / static_cast<float>(n);
            next[i * 4 + 3] = 1.f;
            changed = true;
        }
        groundColor_ = std::move(next);
        if(!changed)
            break;
    }
    // Smoothing: the corners of the hexagonal distance do not show, the rim stays 0
    for(unsigned round = 0; round < SMOOTHING; round++)
    {
        std::vector<float> next = depth_;
        for(unsigned i = 0; i < numNodes; i++)
        {
            if(steps[i] == 0)
                continue;
            float sum = depth_[i];
            for(unsigned dir = 0; dir < NUM_NODE_DIRECTIONS; dir++)
                sum += depth_[rayNeighbour(i % width, i / width, dir, width, height)];
            next[i] = sum / 7.f;
        }
        depth_ = std::move(next);
    }
    // Flow along the rim: the gradient of the depth (least squares over the six neighbours on the undistorted lattice)
    // turned by 90 degrees, full length at a gradient of half a node per node, plus the slow drift
    constexpr float row = 0.8660254f;
    static constexpr std::array<std::array<float, 2>, NUM_NODE_DIRECTIONS> dirs = {
      {{{1.f, 0.f}}, {{0.5f, row}}, {{-0.5f, row}}, {{-1.f, 0.f}}, {{-0.5f, -row}}, {{0.5f, -row}}}};
    for(unsigned i = 0; i < numNodes; i++)
    {
        if(lavaShare_[i] <= 0.f)
            continue;
        float gx = 0.f, gy = 0.f;
        for(unsigned dir = 0; dir < NUM_NODE_DIRECTIONS; dir++)
        {
            const float d = depth_[rayNeighbour(i % width, i / width, dir, width, height)] - depth_[i];
            gx += d * dirs[dir][0];
            gy += d * dirs[dir][1];
        }
        gx /= 3.f;
        gy /= 3.f;
        const float len = std::hypot(gx, gy);
        const float scale = 1.f / std::max(len, 0.5f);
        float fx = -gy * scale + DRIFT[0], fy = gx * scale + DRIFT[1];
        const float flen = std::hypot(fx, fy);
        if(flen > 1.f)
        {
            fx /= flen;
            fy /= flen;
        }
        flow_[i * 2] = fx;
        flow_[i * 2 + 1] = fy;
    }
    // Seam: ground triangles touching the border
    seam_.assign(kind.size(), false);
    attributes_.assign(kind.size() * 3 * VERTEX_FLOATS, 0.f);
    for(unsigned t = 0; t < kind.size(); t++)
    {
        const std::array<unsigned, 3> c = corners(t, width, height);
        // (the ground sees only the borders of plain lava: no seam next to lava with stones)
        const std::vector<uint8_t>& rays = isLava[t] ? rays_ : plainRays_;
        if(kind[t] == Kind::Ground)
            seam_[t] = rays[c[0]] || rays[c[1]] || rays[c[2]];
        const float packed = static_cast<float>(rays[c[0]]) + 64.f * static_cast<float>(rays[c[1]])
                             + 4096.f * static_cast<float>(rays[c[2]]);
        const float cell = static_cast<float>(t % 2u) + (isLava[t] ? 2.f : 0.f);
        for(unsigned k = 0; k < 3; k++)
        {
            float* a = &attributes_[(t * 3 + k) * VERTEX_FLOATS];
            a[0] = depth_[c[k]];
            a[1] = flow_[c[k] * 2];
            a[2] = flow_[c[k] * 2 + 1];
            a[3] = lavaShare_[c[k]];
            a[4] = packed;
            a[5] = cell;
            a[6] = static_cast<float>(k);
            a[7] = stoneShare_[c[k]];
            std::copy_n(&groundColor_[c[k] * 4], 4, a + 8);
        }
    }
}

const LavaProfile& getProfile(Landscape landscape)
{
    switch(landscape)
    {
        case Landscape::Winter: return PROFILE_WINTER;
        case Landscape::Wasteland: return PROFILE_WASTELAND;
        default: return PROFILE_GREENLAND;
    }
}

const RimLook& getRimLook(Landscape landscape)
{
    switch(landscape)
    {
        case Landscape::Winter: return RIM_WINTER;
        case Landscape::Wasteland: return RIM_WASTELAND;
        default: return RIM_GREENLAND;
    }
}

std::optional<std::array<float, 3>> getTextureMeanColor(unsigned texture)
{
    if(!texture)
        return std::nullopt;
    GLint prevTexture = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTexture);
    glBindTexture(GL_TEXTURE_2D, texture);
    GLint width = 0, height = 0;
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &height);
    std::optional<std::array<float, 3>> color;
    if(width > 0 && height > 0)
    {
        std::vector<unsigned char> pixels(static_cast<size_t>(width) * height * 4);
        GLint prevAlign = 4;
        glGetIntegerv(GL_PACK_ALIGNMENT, &prevAlign);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        glPixelStorei(GL_PACK_ALIGNMENT, prevAlign);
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
            color = {{static_cast<float>(sum[0] / count / 255.), static_cast<float>(sum[1] / count / 255.),
                      static_cast<float>(sum[2] / count / 255.)}};
    }
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevTexture));
    return color;
}

std::array<float, 3> getCellRandom(unsigned x, unsigned y)
{
    // The hashes of the shader before the texture (hash2 for the offset, hashUnit of core/glsl/noise.glsl for the
    // value), so the plates stay as they were
    const float cx = static_cast<float>(x), cy = static_cast<float>(y);
    std::array<float, 3> p = {{math::fract(cx * 0.1031f), math::fract(cy * 0.1030f), math::fract(cx * 0.0973f)}};
    float d = p[0] * (p[1] + 33.33f) + p[1] * (p[2] + 33.33f) + p[2] * (p[0] + 33.33f);
    for(float& v : p)
        v += d;
    const float ox = math::fract((p[0] + p[1]) * p[2]), oy = math::fract((p[0] + p[2]) * p[1]);
    std::array<float, 3> q = {
      {math::fract((cx + 17.f) * 0.1031f), math::fract((cy + 43.f) * 0.1031f), math::fract((cx + 17.f) * 0.1031f)}};
    d = q[0] * (q[1] + 33.33f) + q[1] * (q[2] + 33.33f) + q[2] * (q[0] + 33.33f);
    for(float& v : q)
        v += d;
    return {{ox, oy, math::fract((q[0] + q[1]) * q[2])}};
}

StyleFactors getStyleFactors(unsigned style)
{
    switch(std::min(style, MAX_STYLE))
    {
        case 0: return {1.3f, 0.8f, 0.7};
        case 2: return {0.7f, 1.2f, 1.35};
        default: return {1.f, 1.f, 1.};
    }
}

float getPhase(double seconds, double period)
{
    double phase = std::fmod(seconds / period, 1.);
    if(phase < 0)
        phase += 1.;
    return static_cast<float>(phase);
}

double getTime()
{
    return gameTime::getSeconds();
}

const char* getVertexShader()
{
    // The functions of the world noise go right after the #version line (the hot streams are computed per corner)
    static graphicsMod::glsl::Joined source([] {
        std::string s = VERTEX_SHADER.text();
        s.insert(s.find('\n') + 1, worldNoise::getGlsl());
        return s;
    });
    return source.text();
}

const char* getFragmentShader(unsigned look)
{
    // The define of the look and the functions of the world noise and of the triangle border go right after the
    // #version line
    const auto join = [](const char* define) {
        std::string s = FRAGMENT_SHADER.text();
        s.insert(s.find('\n') + 1, std::string(define) + worldNoise::getGlsl() + triangleBorder::getGlsl());
        return s;
    };
    static graphicsMod::glsl::Joined smooth([join] { return join(""); });
    static graphicsMod::glsl::Joined basalt([join] { return join("#define LAVA_BASALT\n"); });
    static graphicsMod::glsl::Joined stonesMelt(
      [join] { return join("#define LAVA_BASALT\n#define LAVA_STONES_MELT\n"); });
    static graphicsMod::glsl::Joined stonesCrust(
      [join] { return join("#define LAVA_BASALT\n#define LAVA_STONES_CRUST\n"); });
    switch(std::min(look, MAX_LOOK))
    {
        case 0: return smooth.text();
        case LOOK_BASALT: return basalt.text();
        case LOOK_STONES_MELT: return stonesMelt.text();
        default: return stonesCrust.text();
    }
}

Info getInfo()
{
    const State& s = state();
    Info info;
    info.available = isAvailable();
    info.enabled = isEnabled();
    info.style = getStyle();
    info.bright = getBright();
    info.rim = getRim();
    info.failed = reg::isFailed(reg::Key::lava);
    info.error = s.error;
    return info;
}

DrawScope::DrawScope(const graphicsMod::frame::FrameContext& context, const LavaField& field,
                     const std::array<float, 2>& periodPx, float shadeScale, Landscape landscape, const Stones& stones)
    : active_(false)
{
    if(!isShown(context) || field.empty() || periodPx[0] <= 0 || periodPx[1] <= 0)
        return;
    const Program* prog = getProgram();
    if(!prog)
        return;
    setUniforms(*prog, periodPx, shadeScale, landscape);
    prevCells_ =
      bindOnUnit(CELL_UNIT, getCellTexture(getCrustCells({{periodPx[0], periodPx[1] * frame::GROUND_Y_SCALE}})));
    prevRandom_ = bindOnUnit(RANDOM_UNIT, getRandomTexture());
    if(prog->detail >= 0)
        prevDetail_ = bindOnUnit(DETAIL_UNIT, getDetailTexture());
    if(stones.texture)
    {
        const std::array<float, 2> texel = getTexel(stones.texture);
        GLint prev = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
        prevTexture_ = prev;
        glBindTexture(GL_TEXTURE_2D, stones.texture);
        glUniform2f(prog->texel, texel[0], texel[1]);
        glUniform1f(prog->stones, 1.f);
        glUniform3fv(prog->stoneTone, 1, stones.tone.data());
        glUniform4fv(prog->stoneHdUv, 1, stones.hdUv.data());
    }
    // Attributes per vertex on texture units 1 and 2, a client array (the terrain may use buffer objects for its other
    // arrays: their pointers are already set, so unbinding the buffer does not change them)
    const float* attr = field.getVertexAttributes().data();
    constexpr GLsizei stride = LavaField::VERTEX_FLOATS * sizeof(float);
    GLint prevBuffer = 0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glClientActiveTexture(GL_TEXTURE1);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glTexCoordPointer(4, GL_FLOAT, stride, attr);
    glClientActiveTexture(GL_TEXTURE2);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glTexCoordPointer(4, GL_FLOAT, stride, attr + 4);
    glClientActiveTexture(GL_TEXTURE3);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glTexCoordPointer(4, GL_FLOAT, stride, attr + 8);
    glClientActiveTexture(GL_TEXTURE0);
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(prevBuffer));
    active_ = true;
}

DrawScope::~DrawScope()
{
    if(!active_)
        return;
    for(const GLenum unit : {GL_TEXTURE1, GL_TEXTURE2, GL_TEXTURE3})
    {
        glClientActiveTexture(unit);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    }
    glClientActiveTexture(GL_TEXTURE0);
    if(prevTexture_ >= 0)
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevTexture_));
    bindOnUnit(CELL_UNIT, static_cast<GLuint>(prevCells_));
    bindOnUnit(RANDOM_UNIT, static_cast<GLuint>(prevRandom_));
    if(prevDetail_ >= 0)
        bindOnUnit(DETAIL_UNIT, static_cast<GLuint>(prevDetail_));
    glUseProgram(0);
}

static_assert(sizeof(SeamVertex) == (5 + LavaField::VERTEX_FLOATS) * sizeof(float),
              "SeamVertex is read as a packed client array");

void appendSeam(std::vector<SeamVertex>& out, const LavaField& field, unsigned triangle,
                const std::array<std::array<float, 2>, 3>& pos, const std::array<float, 3>& shade)
{
    const std::vector<float>& attr = field.getVertexAttributes();
    for(unsigned k = 0; k < 3; k++)
    {
        SeamVertex v;
        v.x = pos[k][0];
        v.y = pos[k][1];
        v.r = v.g = v.b = shade[k];
        std::copy_n(attr.begin() + (triangle * 3 + k) * LavaField::VERTEX_FLOATS, LavaField::VERTEX_FLOATS,
                    v.attr.begin());
        out.push_back(v);
    }
}

void drawSeam(const graphicsMod::frame::FrameContext& context, const std::vector<SeamVertex>& vertices,
              const std::array<float, 2>& periodPx, float shadeScale, Landscape landscape)
{
    if(vertices.empty() || !isShown(context) || periodPx[0] <= 0 || periodPx[1] <= 0)
        return;
    const Program* prog = getProgram();
    if(!prog)
        return;
    setUniforms(*prog, periodPx, shadeScale, landscape);
    glUniform1f(prog->seam, 1.f);
    const GLint prevRandom = bindOnUnit(RANDOM_UNIT, getRandomTexture());
    GLint prevBuffer = 0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    constexpr GLsizei stride = sizeof(SeamVertex);
    const SeamVertex& v0 = vertices.front();
    glVertexPointer(2, GL_FLOAT, stride, &v0.x);
    glColorPointer(3, GL_FLOAT, stride, &v0.r);
    // (unit 0 is not read by the seam, but its array must be valid for the vertices drawn)
    glTexCoordPointer(2, GL_FLOAT, stride, &v0.x);
    glClientActiveTexture(GL_TEXTURE1);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glTexCoordPointer(4, GL_FLOAT, stride, v0.attr.data());
    glClientActiveTexture(GL_TEXTURE2);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glTexCoordPointer(4, GL_FLOAT, stride, v0.attr.data() + 4);
    glClientActiveTexture(GL_TEXTURE3);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glTexCoordPointer(4, GL_FLOAT, stride, v0.attr.data() + 8);
    glClientActiveTexture(GL_TEXTURE0);
    // Rim from the ground: a factor on the ground drawn (ground * (color + 1 - alpha), the alpha of the target stays);
    // else premultiplied: the charred ground covers, the glow adds light
    if(getRim() > 0)
        glBlendFunc(GL_DST_COLOR, GL_ONE_MINUS_SRC_ALPHA);
    else
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size()));
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    for(const GLenum unit : {GL_TEXTURE1, GL_TEXTURE2, GL_TEXTURE3})
    {
        glClientActiveTexture(unit);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    }
    glClientActiveTexture(GL_TEXTURE0);
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(prevBuffer));
    bindOnUnit(RANDOM_UNIT, static_cast<GLuint>(prevRandom));
    glUseProgram(0);
}

} // namespace graphicsMod::lavaSurface
