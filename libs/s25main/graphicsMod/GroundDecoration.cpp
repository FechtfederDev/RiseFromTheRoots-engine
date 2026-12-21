// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GroundDecoration.h"
#include "CaptureMask.h"
#include "GameTime.h"
#include "Register.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/core/StreamArrays.h"
#include "graphicsMod/core/WorldNoise.h"
#include "graphicsMod/frame/FrameContext.h"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

namespace graphicsMod::groundDecoration {
namespace reg = graphicsMod::reg;

namespace {
    // GLSL 1.20 with the fixed function inputs. Texture units 1 and 2 hold the profile of the corner, the vertex color
    // the shading (red) and the share of the node left free by the game (green).
    const graphicsMod::glsl::Source VERTEX_SHADER("terrain/GroundDecoration.vert.glsl");

    // Everything is placed on lattices of cells fixed to the world (world pixels as drawn, the number of cells across
    // the map is whole, so it wraps with the map), each cell gets its values from a hash of its wrapped coordinates.
    // The fragment looks up the few cells whose content can reach it: a tuft stands on its root and reaches at most
    // REACH_PX to the sides and its height upwards, so the cells of roots below and beside the fragment are enough.
    // The profile is interpolated linearly over the triangle; at the root of a tuft it is extrapolated with the
    // derivatives, so a tuft looks the same from every fragment it covers. The result is premultiplied:
    // color = what is below * alpha + rgb (blended with GL_ONE, GL_SRC_ALPHA).
    const graphicsMod::glsl::Source FRAGMENT_SHADER("terrain/GroundDecoration.frag.glsl");

    // BEGIN DECO PROFILES (parsed by external benchmarks)
    // {grass, stones, cracks, dust, height, dry, flowers, size} by terrain number of the original game (s2Id). No
    // stones on the meadows, the savannah, the steppe, the beach and the sand of the wasteland (they make the picture
    // look dirty); the scree of the flat mountain and the dark stones of the wasteland stay
    struct ProfileEntry
    {
        unsigned s2Id;
        Profile profile;
    };
    constexpr std::array<ProfileEntry, 9> PROFILES_GREENLAND = {{
      {0x08, {0.9f, 0.f, 0.f, 0.f, 1.0f, 0.06f, 0.22f, 1.f}},    // meadow 1
      {0x09, {0.95f, 0.f, 0.f, 0.f, 1.1f, 0.0f, 0.26f, 1.f}},    // meadow 2
      {0x0A, {0.85f, 0.f, 0.f, 0.f, 0.95f, 0.12f, 0.16f, 1.f}},  // meadow 3
      {0x0F, {0.9f, 0.f, 0.f, 0.f, 1.0f, 0.05f, 0.6f, 1.f}},     // meadow with flowers
      {0x00, {0.55f, 0.f, 0.f, 0.08f, 0.9f, 0.55f, 0.03f, 1.f}}, // savannah
      {0x0E, {0.40f, 0.f, 0.04f, 0.18f, 0.75f, 0.8f, 0.f, 1.f}}, // steppe
      {0x12, {0.60f, 0.f, 0.f, 0.f, 0.8f, 0.15f, 0.08f, 1.1f}},  // mountain meadow
      {0x04, {0.06f, 0.f, 0.f, 0.3f, 0.6f, 1.f, 0.f, 0.9f}},     // desert (walkable)
      {0x22, {0.03f, 0.16f, 0.f, 0.f, 0.5f, 0.6f, 0.f, 1.5f}},   // flat mountain: sparse scree, no pebbles
    }};
    // Wasteland (default): grass, dark stones, short cracks and dust, fewer and fainter by the stage of the look
    // (getWastelandCalm)
    constexpr std::array<ProfileEntry, 9> PROFILES_WASTELAND = {{
      {0x00, {0.45f, 0.36f, 0.30f, 0.25f, 0.75f, 0.8f, 0.f, 1.2f}}, // dark steppe
      {0x0E, {0.40f, 0.36f, 0.32f, 0.3f, 0.7f, 0.85f, 0.f, 1.2f}},  // light steppe
      {0x08, {0.70f, 0.2f, 0.08f, 0.05f, 0.85f, 0.5f, 0.03f, 1.f}}, // pasture 1
      {0x09, {0.72f, 0.18f, 0.08f, 0.05f, 0.85f, 0.45f, 0.03f, 1.f}},
      {0x0A, {0.68f, 0.22f, 0.1f, 0.05f, 0.8f, 0.55f, 0.03f, 1.f}},
      {0x0F, {0.60f, 0.14f, 0.03f, 0.05f, 0.85f, 0.45f, 0.18f, 1.f}},  // pasture with flowers
      {0x12, {0.45f, 0.32f, 0.05f, 0.05f, 0.75f, 0.55f, 0.02f, 1.2f}}, // alpine pasture
      {0x04, {0.08f, 0.f, 0.42f, 0.35f, 0.55f, 1.f, 0.f, 1.4f}},       // wasteland 1
      {0x07, {0.08f, 0.f, 0.42f, 0.35f, 0.55f, 1.f, 0.f, 1.4f}},       // wasteland 2
    }};
    // END DECO PROFILES

    // Swamp plants: one quad per clump around its root (texture unit 1: root, height, kind; unit 2: random values;
    // vertex color: shading and the share left free at the root). The wind moves the tips of the whole clump alike.
    const graphicsMod::glsl::Source SWAMP_VERTEX_SHADER("terrain/GroundDecoration.swamp.vert.glsl");

    // A clump is a few painted strokes (two segments each: they bend), tapering from the foot to the tip, the color
    // from the base to the tip, lighter where they lean towards the light (left). Calm and painted as the ground:
    // few strokes, soft tones, no fine texture. Premultiplied as the grass.
    const graphicsMod::glsl::Source SWAMP_FRAGMENT_SHADER("terrain/GroundDecoration.swamp.frag.glsl");

    struct Program
    {
        gl::Program program;
        GLint period = -1, grassCells = -1, stoneCells = -1, crackCells = -1, shadeScale = -1, densityScale = -1,
              fade = -1;
        GLint wind = -1, lush = -1, dry = -1, stone = -1, crack = -1, dust = -1, bare = -1;
        std::array<GLint, 3> random = {{-1, -1, -1}};
        GLint calm = -1;
        GLint bareNoise = -1, bareBase = -1, bareToneBase = -1;
    };
    /// Programs: greenland (and winter), wasteland in the calm look (CALM)
    enum ProgramKind : unsigned
    {
        PROGRAM_GREENLAND,
        PROGRAM_CALM,
        NUM_PROGRAMS
    };
    constexpr std::array<GLenum, 3> RANDOM_UNITS = {{GL_TEXTURE3, GL_TEXTURE4, GL_TEXTURE5}};
    constexpr std::array<const char*, 3> RANDOM_NAMES = {{"uGrassRandom", "uStoneRandom", "uCrackRandom"}};
    constexpr std::array<std::array<float, 2>, 3> CELL_PX = {{GRASS_CELL_PX, STONE_CELL_PX, CRACK_CELL_PX}};

    struct State
    {
        std::string error;
        /// Programs by ProgramKind
        std::array<Program, NUM_PROGRAMS> progs;
        /// Textures of random values per lattice, for this many cells
        std::array<gl::Texture, 3> tables;
        std::array<std::array<float, 2>, 3> tableCells{};
        unsigned triangles = 0;
        double cpuMs = 0.;
        gl::Program swampProgram;
        GLint swampShadeScale = -1, swampWind = -1;
        std::string swampError;
        unsigned swampClumps = 0;
        double swampCpuMs = 0.;
        std::array<unsigned, 5> coastClumps{};
        unsigned coastShoreNodes = 0;
        /// Indices of the quads drawn so far (two triangles per 4 vertices)
        std::vector<unsigned> swampIndices;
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
        for(Program& prog : s.progs)
            prog = Program{};
        for(gl::Texture& t : s.tables)
            t.reset();
        s.tableCells = {};
        s.swampProgram.reset();
    }

    /// Texture of the random values of a lattice (created when the number of cells changes: a new map)
    GLuint getTable(Lattice lattice, const std::array<float, 2>& cells)
    {
        State& s = state();
        const auto i = static_cast<unsigned>(lattice);
        if(s.tables[i].isValid() && s.tableCells[i] == cells)
            return s.tables[i].get();
        const auto w = static_cast<unsigned>(cells[0]), h = static_cast<unsigned>(cells[1]);
        std::vector<uint8_t> data(static_cast<size_t>(w) * h * 8);
        for(unsigned y = 0; y < h; y++)
        {
            for(unsigned x = 0; x < w; x++)
            {
                uint8_t* px = &data[(static_cast<size_t>(y) * w + x) * 8];
                for(unsigned k = 0; k < 8; k++)
                    px[k] = static_cast<uint8_t>(std::lround(getCellRandom(lattice, x, y, k) * 255.f));
            }
        }
        if(!s.tables[i].isValid())
            s.tables[i].create();
        GLint prev = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
        glBindTexture(GL_TEXTURE_2D, s.tables[i].get());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(w * 2), static_cast<GLsizei>(h), 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, data.data());
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prev));
        s.tableCells[i] = cells;
        return s.tables[i].get();
    }

    /// Binds a texture on a unit, returns the texture bound there before (the active unit stays)
    GLint bindOnUnit(GLenum unit, GLuint texture)
    {
        GLint active = GL_TEXTURE0, prev = 0;
        glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
        glActiveTexture(unit);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
        glBindTexture(GL_TEXTURE_2D, texture);
        glActiveTexture(static_cast<GLenum>(active));
        return prev;
    }

    /// Program for the current GL context, created on first use. nullptr if the driver lacks something.
    const Program* getProgram(ProgramKind kind)
    {
        State& s = state();
        Program& p = s.progs[kind];
        if(p.program.isValid() || reg::isFailed(reg::Key::deco))
            return p.program.isValid() ? &p : nullptr;
        try
        {
            graphicsMod::fallback::require(glCreateShader && glUseProgram && glClientActiveTexture
                                             && glBlendFuncSeparate,
                                           "OpenGL shaders (2.0) are not available");
            p.program = graphicsMod::glProgram::build(
              getVertexShader(), kind == PROGRAM_CALM ? getCalmWastelandFragmentShader() : getFragmentShader(),
              "ground decoration shader (vertex)", "ground decoration shader (fragment)",
              "ground decoration shader (link)");
            const GLuint program = p.program.get();
            p.period = glGetUniformLocation(program, "uPeriod");
            p.grassCells = glGetUniformLocation(program, "uGrassCells");
            p.stoneCells = glGetUniformLocation(program, "uStoneCells");
            p.crackCells = glGetUniformLocation(program, "uCrackCells");
            p.shadeScale = glGetUniformLocation(program, "uShadeScale");
            p.densityScale = glGetUniformLocation(program, "uDensityScale");
            p.fade = glGetUniformLocation(program, "uFade");
            p.wind = glGetUniformLocation(program, "uWind");
            p.lush = glGetUniformLocation(program, "uLush");
            p.dry = glGetUniformLocation(program, "uDry");
            p.stone = glGetUniformLocation(program, "uStone");
            p.crack = glGetUniformLocation(program, "uCrack");
            p.dust = glGetUniformLocation(program, "uDust");
            p.bare = glGetUniformLocation(program, "uBare");
            for(unsigned i = 0; i < p.random.size(); i++)
                p.random[i] = glGetUniformLocation(program, RANDOM_NAMES[i]);
            p.calm = glGetUniformLocation(program, "uCalm");
            p.bareNoise = glGetUniformLocation(program, "uBareNoise");
            p.bareBase = glGetUniformLocation(program, "uBareBase");
            p.bareToneBase = glGetUniformLocation(program, "uBareToneBase");
            LOG.write(kind == PROGRAM_CALM ? "Ground decoration shader (wasteland) ready\n" :
                                             "Ground decoration shader ready\n");
        } catch(const std::exception& e)
        {
            reg::fail(reg::Key::deco, e.what());
            s.error = e.what();
            LOG.write("Ground decoration shader is not available, drawing no decoration: %1%\n") % s.error;
            return nullptr;
        }
        return &p;
    }

    /// Program of the swamp plants for the current GL context, created on first use. nullptr if it failed.
    GLuint getSwampProgram()
    {
        State& s = state();
        if(s.swampProgram.isValid() || reg::isFailed(reg::Key::deco_swamp))
            return s.swampProgram.get();
        try
        {
            graphicsMod::fallback::require(glCreateShader && glUseProgram && glClientActiveTexture
                                             && glBlendFuncSeparate,
                                           "OpenGL shaders (2.0) are not available");
            s.swampProgram = graphicsMod::glProgram::build(
              getSwampVertexShader(), getSwampFragmentShader(), "ground decoration shader (swamp vertex)",
              "ground decoration shader (swamp fragment)", "swamp plants shader (link)");
            const GLuint program = s.swampProgram.get();
            s.swampShadeScale = glGetUniformLocation(program, "uShadeScale");
            s.swampWind = glGetUniformLocation(program, "uWind");
            LOG.write("Swamp plants shader ready\n");
        } catch(const std::exception& e)
        {
            // (the reeds at the coast are drawn with it as well)
            reg::fail(reg::Key::deco_swamp, e.what());
            reg::fail(reg::Key::deco_coast, e.what());
            s.swampError = e.what();
            LOG.write("Swamp plants shader is not available, drawing no swamp plants: %1%\n") % s.swampError;
        }
        return s.swampProgram.get();
    }

    float swampSmooth(float e0, float e1, float v)
    {
        const float t = std::clamp((v - e0) / (e1 - e0), 0.f, 1.f);
        return t * t * (3.f - 2.f * t);
    }

    void setColor(GLint location, const std::array<float, 3>& c) { glUniform3f(location, c[0], c[1], c[2]); }
} // namespace

void setEnabled(bool enabled)
{
    reg::set(reg::Key::deco, enabled ? 1 : 0);
}

bool isEnabled()
{
    return (reg::value(reg::Key::deco) != 0);
}

static_assert(static_cast<int>(MAX_DENSITY) == reg::entry(reg::Key::deco_density).maxValue);
void setDensity(unsigned density)
{
    reg::set(reg::Key::deco_density, static_cast<int>(std::min(density, MAX_DENSITY)));
}

unsigned getDensity()
{
    return static_cast<unsigned>(reg::value(reg::Key::deco_density));
}

float getDensityFactor(unsigned density)
{
    switch(std::min(density, MAX_DENSITY))
    {
        case 0: return 0.55f;
        case 2: return 1.35f;
        default: return 1.f;
    }
}

static_assert(static_cast<int>(MAX_VARIATION) == reg::entry(reg::Key::deco_variation).maxValue);
void setVariation(unsigned variation)
{
    reg::set(reg::Key::deco_variation, static_cast<int>(std::min(variation, MAX_VARIATION)));
}

unsigned getVariation()
{
    return static_cast<unsigned>(reg::value(reg::Key::deco_variation));
}

float getVariationStrength(unsigned variation)
{
    static constexpr std::array<float, MAX_VARIATION + 1> STRENGTH = {{0.f, 0.5f, 1.f, 1.5f}};
    return STRENGTH[std::min(variation, MAX_VARIATION)];
}

static_assert(static_cast<int>(MAX_BARE) == reg::entry(reg::Key::deco_bare).maxValue);
void setBare(unsigned level)
{
    reg::set(reg::Key::deco_bare, static_cast<int>(std::min(level, MAX_BARE)));
}

unsigned getBare()
{
    return static_cast<unsigned>(reg::value(reg::Key::deco_bare));
}

float getBareAmplitude(unsigned level)
{
    // (level 1 meanders as far as the sine patterns did)
    static constexpr std::array<float, MAX_BARE + 1> AMPLITUDE = {{0.f, 0.3f, 0.45f, 0.6f}};
    return AMPLITUDE[std::min(level, MAX_BARE)];
}

namespace {
    /// Value noise on a lattice of nu x nv cells over the map (u, v in cells, wraps), smooth, -1..1
    float valueNoise(float u, float v, unsigned nu, unsigned nv, unsigned salt)
    {
        const float fu = std::floor(u), fv = std::floor(v);
        const float tu = u - fu, tv = v - fv;
        const float su = tu * tu * (3.f - 2.f * tu), sv = tv * tv * (3.f - 2.f * tv);
        const auto wrap = [](float i, unsigned n) {
            const long m = static_cast<long>(n);
            return static_cast<unsigned>(((static_cast<long>(i) % m) + m) % m);
        };
        const unsigned i0 = wrap(fu, nu), i1 = wrap(fu + 1.f, nu), j0 = wrap(fv, nv), j1 = wrap(fv + 1.f, nv);
        const auto r = [salt](unsigned i, unsigned j) { return getNodeRandom(i, j, salt) * 2.f - 1.f; };
        const float a = r(i0, j0) + (r(i1, j0) - r(i0, j0)) * su;
        const float b = r(i0, j1) + (r(i1, j1) - r(i0, j1)) * su;
        return a + (b - a) * sv;
    }

    /// Octaves of value noise at node (x, y): lattices of the given sizes in nodes (rows are sqrt(3)/2 nodes apart,
    /// odd rows shifted half a node), weights, normalised to about -1..1 (standard deviation about 0.5)
    template<size_t N>
    float octaves(unsigned x, unsigned y, unsigned w, unsigned h, const std::array<std::pair<float, float>, N>& oct,
                  unsigned salt)
    {
        float sum = 0.f, norm = 0.f;
        for(unsigned k = 0; k < N; k++)
        {
            const unsigned nu = std::max(1u, static_cast<unsigned>(std::lround(w / oct[k].first)));
            const unsigned nv = std::max(1u, static_cast<unsigned>(std::lround(h * 0.8660254f / oct[k].first)));
            const float u = (static_cast<float>(x) + 0.5f * static_cast<float>(y & 1u)) * nu / w;
            const float v = static_cast<float>(y) * nv / h;
            sum += oct[k].second * valueNoise(u, v, nu, nv, salt + k * 7919u);
            norm += oct[k].second;
        }
        return std::clamp(sum / norm * 1.6f, -1.f, 1.f);
    }
} // namespace

std::array<float, VARIATION_FLOATS> getVariationField(unsigned x, unsigned y, unsigned width, unsigned height)
{
    constexpr std::array<std::pair<float, float>, 3> LARGE = {{{10.f, 0.55f}, {5.f, 0.3f}, {2.5f, 0.15f}}};
    constexpr std::array<std::pair<float, float>, 2> SMALL = {{{2.f, 0.6f}, {1.f, 0.4f}}};
    constexpr std::array<std::pair<float, float>, 2> ISLANDS = {{{4.f, 0.7f}, {2.f, 0.3f}}};
    return {{octaves(x, y, width, height, LARGE, 1000u), octaves(x, y, width, height, LARGE, 2000u),
             std::max(0.f, octaves(x, y, width, height, SMALL, 3000u)),
             std::max(0.f, octaves(x, y, width, height, ISLANDS, 4000u))}};
}

float getFineVariation(unsigned x, unsigned y, unsigned width, unsigned height)
{
    constexpr std::array<std::pair<float, float>, 2> FINE = {{{4.f, 0.6f}, {2.f, 0.4f}}};
    return octaves(x, y, width, height, FINE, 5000u);
}

float applyVariation(std::array<float, PROFILE_FLOATS>& profile, const std::array<float, VARIATION_FLOATS>& field,
                     unsigned variation)
{
    const float k = getVariationStrength(variation);
    // (no decoration at the node, e.g. at the shore: no bare patch either)
    if(k <= 0.f || profile[0] + profile[1] + profile[2] + profile[3] <= 0.f)
        return 0.f;
    const auto smooth = [](float e0, float e1, float v) {
        const float t = std::clamp((v - e0) / (e1 - e0), 0.f, 1.f);
        return t * t * (3.f - 2.f * t);
    };
    // Tussocks of long grass and stretches of short lawn
    const float tall = smooth(0.2f, 0.7f, field[0]);
    const float lawn = smooth(0.15f, 0.6f, -field[0]);
    profile[4] *= std::max(0.3f, 1.f + k * (1.15f * tall - 0.45f * lawn));
    profile[0] *= std::clamp(1.f + k * (0.35f * field[1] + 0.2f * tall - 0.15f * lawn), 0.2f, 1.8f);
    // Small bare patches: less grass and flowers, a few more stones, some dust in the wasteland
    const float bare = std::min(1.f, k) * smooth(0.58f - 0.08f * k, 0.8f - 0.05f * k, field[2]);
    profile[0] *= 1.f - 0.9f * bare;
    profile[6] *= 1.f - bare;
    profile[1] = std::min(1.f, profile[1] * (1.f + 1.5f * bare));
    profile[3] = std::min(1.f, profile[3] + 0.25f * bare * profile[5]);
    // Islands of flowers instead of evenly spread ones (about the same number)
    const float island = smooth(0.25f, 0.65f, field[3]);
    profile[6] = std::min(1.f, profile[6] * (1.f + std::min(1.f, k) * (0.1f + 3.f * island - 1.f)));
    return bare;
}

void setWind(bool wind)
{
    reg::set(reg::Key::deco_wind, wind ? 1 : 0);
}

bool getWind()
{
    return (reg::value(reg::Key::deco_wind) != 0);
}

bool isAvailable()
{
#ifdef RTTR_GROUND_DECORATION
    return true;
#else
    return false;
#endif
}

bool isShown(const graphicsMod::frame::FrameContext& context)
{
    return isAvailable() && (reg::value(reg::Key::deco) != 0) && !reg::isFailed(reg::Key::deco)
           && context.isLookActive() && !captureMask::isActive();
}

bool hasSandDecoration()
{
    // The switch is looked up by its key, without it the sand is decorated
    static const reg::Entry* const entry = reg::find("deco_sand");
    return !entry || reg::value(reg::keyOf(*entry)) != 0;
}

std::optional<Profile> getProfile(Landscape landscape, unsigned s2Id)
{
    // (the deserts and beaches of the greenland and the sand of the wasteland: S2 terrains 4 and 7)
    if((s2Id == 0x04 || s2Id == 0x07) && landscape != Landscape::Winter && !hasSandDecoration())
        return std::nullopt;
    const auto find = [s2Id](const auto& table) -> std::optional<Profile> {
        for(const ProfileEntry& e : table)
        {
            if(e.s2Id == s2Id)
                return e.profile;
        }
        return std::nullopt;
    };
    switch(landscape)
    {
        case Landscape::Greenland:
            // (the second desert, S2 terrain 7, has the texture of the first: decorated alike with deco_bare)
            if(s2Id == 0x07 && static_cast<unsigned>(reg::value(reg::Key::deco_bare)) > 0)
                return getProfile(landscape, 0x04);
            return find(PROFILES_GREENLAND);
        case Landscape::Wasteland: return find(PROFILES_WASTELAND);
        case Landscape::Winter: break;
    }
    return std::nullopt;
}

std::array<float, PROFILE_FLOATS> getNodeProfile(const std::array<std::optional<Profile>, 6>& triangles)
{
    std::array<float, PROFILE_FLOATS> sum{};
    unsigned n = 0;
    for(const auto& t : triangles)
    {
        if(!t)
            continue;
        const std::array<float, PROFILE_FLOATS> v = {
          {t->grass, t->stones, t->cracks, t->dust, t->height, t->dry, t->flowers, t->size}};
        for(unsigned i = 0; i < PROFILE_FLOATS; i++)
            sum[i] += v[i];
        n++;
    }
    std::array<float, PROFILE_FLOATS> out{};
    if(n == 0)
        return out;
    const float share = static_cast<float>(n) / static_cast<float>(triangles.size());
    for(unsigned i = 0; i < PROFILE_FLOATS; i++)
        out[i] = sum[i] / static_cast<float>(n);
    // Densities fade towards terrain without decoration (look values stay those of the decorated terrain)
    for(unsigned i = 0; i < 4; i++)
        out[i] *= share * share;
    return out;
}

float getNodeRandom(unsigned x, unsigned y, unsigned salt)
{
    uint32_t h = x * 0x8da6b343u ^ y * 0xd8163841u ^ salt * 0xcb1ab31fu;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return static_cast<float>(h >> 8) / 16777216.f;
}

float getCellRandom(Lattice lattice, unsigned x, unsigned y, unsigned k)
{
    return getNodeRandom(x, y, 16u + static_cast<unsigned>(lattice) * 8u + k);
}

void addPatches(std::array<float, PROFILE_FLOATS>& profile, unsigned x, unsigned y)
{
    profile[0] = std::min(1.f, profile[0] * (0.35f + 1.3f * getNodeRandom(x, y, 1)));
    profile[6] = std::min(1.f, profile[6] * (0.2f + 1.6f * getNodeRandom(x, y, 2)));
}

std::array<float, 2> getCellCount(const std::array<float, 2>& cellPx, const std::array<float, 2>& periodPx)
{
    return {{std::max(1.f, std::round(periodPx[0] / cellPx[0])), std::max(1.f, std::round(periodPx[1] / cellPx[1]))}};
}

const Colors& getColors(Landscape landscape)
{
    if(landscape == Landscape::Wasteland)
        return COLORS_WASTELAND;
    return COLORS_GREENLAND;
}

double getTime()
{
    return gameTime::getSeconds();
}

float getPhase(double seconds, double period)
{
    const double cycles = seconds / period;
    return static_cast<float>((cycles - std::floor(cycles)) * 6.283185307179586);
}

const char* getVertexShader()
{
    return VERTEX_SHADER;
}

const char* getFragmentShader()
{
    // (the world noise right after the version line, for the bare patches)
    static graphicsMod::glsl::Joined source([] {
        std::string s = FRAGMENT_SHADER.text();
        s.insert(s.find('\n') + 1, worldNoise::getGlsl());
        return s;
    });
    return source.text();
}

const char* getCalmWastelandFragmentShader()
{
    static graphicsMod::glsl::Joined source([] {
        std::string s = getFragmentShader();
        s.insert(s.find('\n') + 1, "#define CALM 1\n");
        return s;
    });
    return source.text();
}

namespace {
    /// Switches of the landscapes with decoration in the register, in the order of Landscape
    reg::Key getLandscapeKey(Landscape landscape)
    {
        constexpr std::array<reg::Key, 3> keys = {
          {reg::Key::deco_greenland, reg::Key::deco_wasteland, reg::Key::deco_winter}};
        return keys[static_cast<unsigned>(landscape)];
    }
} // namespace

void setLandscapeEnabled(Landscape landscape, bool enabled)
{
    reg::set(getLandscapeKey(landscape), enabled ? 1 : 0);
}

bool isLandscapeEnabled(Landscape landscape)
{
    return reg::value(getLandscapeKey(landscape)) != 0;
}

static_assert(static_cast<int>(MAX_WASTELAND_LOOK) == reg::entry(reg::Key::deco_wasteland_look).maxValue);
void setWastelandLook(unsigned look)
{
    reg::set(reg::Key::deco_wasteland_look, static_cast<int>(std::min(look, MAX_WASTELAND_LOOK)));
}

unsigned getWastelandLook()
{
    return static_cast<unsigned>(reg::value(reg::Key::deco_wasteland_look));
}

std::array<float, 2> getWastelandCalm(unsigned look)
{
    // (density, opacity): together about a quarter and a half of the calm look
    switch(look)
    {
        case 0: return {{0.4f, 0.6f}};
        case 1: return {{0.6f, 0.8f}};
        default: return {{1.f, 1.f}};
    }
}

Info getInfo()
{
    const State& s = state();
    Info info;
    info.available = isAvailable();
    info.enabled = isEnabled();
    info.density = getDensity();
    info.variation = getVariation();
    info.landscapes = {{isLandscapeEnabled(Landscape::Greenland), isLandscapeEnabled(Landscape::Wasteland),
                        isLandscapeEnabled(Landscape::Winter)}};
    info.wastelandLook = getWastelandLook();
    info.wind = getWind();
    info.failed = reg::isFailed(reg::Key::deco);
    info.error = s.error;
    info.triangles = s.triangles;
    info.cpuMs = s.cpuMs;
    info.swamp = getSwamp();
    info.coast = getCoast();
    info.swampClumps = s.swampClumps;
    info.swampCpuMs = s.swampCpuMs;
    info.coastClumps = s.coastClumps;
    info.coastShoreNodes = s.coastShoreNodes;
    info.swampFailed = reg::isFailed(reg::Key::deco_swamp);
    info.swampError = s.swampError;
    return info;
}

void reportFrame(unsigned triangles, double cpuMs)
{
    state().triangles = triangles;
    state().cpuMs = cpuMs;
}

static_assert(sizeof(Vertex) == (5 + PROFILE_FLOATS) * sizeof(float), "Vertex is read as a packed client array");

void draw(const graphicsMod::frame::FrameContext& context, const std::vector<Vertex>& vertices,
          const std::vector<unsigned>& indices, const std::array<float, 2>& periodPx, float shadeScale,
          Landscape landscape, float fade)
{
    if(vertices.empty() || indices.empty() || !isShown(context) || periodPx[0] <= 0 || periodPx[1] <= 0)
        return;
    const bool waste = landscape == Landscape::Wasteland;
    const Program* prog = getProgram(waste ? PROGRAM_CALM : PROGRAM_GREENLAND);
    if(!prog)
        return;
    glUseProgram(prog->program.get());
    if(waste)
    {
        const std::array<float, 2> calm = getWastelandCalm(getWastelandLook());
        glUniform2f(prog->calm, calm[0], calm[1]);
    }
    glUniform2f(prog->period, periodPx[0], periodPx[1]);
    {
        // (bare patches from world noise: bases of the layers on the ground, y foreshortened as drawn)
        const std::array<float, 2> ground = {{periodPx[0], periodPx[1] * frame::GROUND_Y_SCALE}};
        const std::array<float, 2> b0 = worldNoise::getBase(BARE_CELL_PX[0], {{1.f, 2.f}}, ground);
        const std::array<float, 2> b1 = worldNoise::getBase(BARE_CELL_PX[1], {{3.f, 1.f}}, ground);
        const std::array<float, 2> b2 = worldNoise::getBase(BARE_CELL_PX[2], {{2.f, 3.f}}, ground);
        glUniform1f(prog->bareNoise, getBareAmplitude(getBare()));
        glUniform4f(prog->bareBase, b0[0], b0[1], b1[0], b1[1]);
        glUniform2f(prog->bareToneBase, b2[0], b2[1]);
    }
    const auto setCells = [&](GLint location, const std::array<float, 2>& cellPx) {
        const std::array<float, 2> n = getCellCount(cellPx, periodPx);
        glUniform2f(location, n[0], n[1]);
    };
    setCells(prog->grassCells, GRASS_CELL_PX);
    setCells(prog->stoneCells, STONE_CELL_PX);
    setCells(prog->crackCells, CRACK_CELL_PX);
    std::array<GLint, 3> prevTables{};
    for(unsigned i = 0; i < RANDOM_UNITS.size(); i++)
    {
        glUniform1i(prog->random[i], static_cast<GLint>(RANDOM_UNITS[i] - GL_TEXTURE0));
        prevTables[i] =
          bindOnUnit(RANDOM_UNITS[i], getTable(static_cast<Lattice>(i), getCellCount(CELL_PX[i], periodPx)));
    }
    glUniform1f(prog->shadeScale, shadeScale);
    const float density = getDensityFactor(getDensity());
    glUniform2f(prog->densityScale, density, std::sqrt(density));
    glUniform1f(prog->fade, fade);
    const double t = getTime();
    glUniform3f(prog->wind, getPhase(t, WIND_PERIOD_S), getPhase(t, GUST_PERIOD_S), getWind() ? WIND_SWAY : 0.f);
    const Colors& colors = getColors(landscape);
    setColor(prog->lush, colors.lush);
    setColor(prog->dry, colors.dry);
    setColor(prog->stone, colors.stone);
    setColor(prog->crack, colors.crack);
    setColor(prog->dust, colors.dust);
    setColor(prog->bare, colors.bare);

    GLint prevBuffer = 0, prevElements = 0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuffer);
    glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &prevElements);
    // (the vertices in one copy in a buffer object, see streamArrays)
    const graphicsMod::streamArrays::Upload stream(vertices.data(), vertices.size() * sizeof(Vertex));
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    constexpr GLsizei stride = sizeof(Vertex);
    const Vertex& v0 = vertices.front();
    glVertexPointer(2, GL_FLOAT, stride, stream.at(&v0.x));
    glColorPointer(3, GL_FLOAT, stride, stream.at(&v0.r));
    // (unit 0 is not read, but its array must be valid for the vertices drawn)
    glTexCoordPointer(2, GL_FLOAT, stride, stream.at(&v0.x));
    glClientActiveTexture(GL_TEXTURE1);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glTexCoordPointer(4, GL_FLOAT, stride, stream.at(v0.profile.data()));
    glClientActiveTexture(GL_TEXTURE2);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glTexCoordPointer(4, GL_FLOAT, stride, stream.at(v0.profile.data() + 4));
    glClientActiveTexture(GL_TEXTURE0);
    // Premultiplied: what is below times alpha plus the color of the decoration; the alpha of the target stays
    // (alpha is the share of what is below: 0 where a stone or a flower covers it, which the alpha test of the fixed
    // function path would drop)
    const GLboolean alphaTest = glIsEnabled(GL_ALPHA_TEST);
    if(alphaTest)
        glDisable(GL_ALPHA_TEST);
    glBlendFuncSeparate(GL_ONE, GL_SRC_ALPHA, GL_ZERO, GL_ONE);
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(indices.size()), GL_UNSIGNED_INT, indices.data());
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if(alphaTest)
        glEnable(GL_ALPHA_TEST);
    for(const GLenum unit : {GL_TEXTURE1, GL_TEXTURE2})
    {
        glClientActiveTexture(unit);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    }
    glClientActiveTexture(GL_TEXTURE0);
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(prevBuffer));
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLuint>(prevElements));
    for(unsigned i = 0; i < RANDOM_UNITS.size(); i++)
        bindOnUnit(RANDOM_UNITS[i], static_cast<GLuint>(prevTables[i]));
    glUseProgram(0);
}

static_assert(static_cast<int>(MAX_SWAMP) == reg::entry(reg::Key::deco_swamp).maxValue);
void setSwamp(unsigned stage)
{
    reg::set(reg::Key::deco_swamp, static_cast<int>(std::min(stage, MAX_SWAMP)));
}

unsigned getSwamp()
{
    return static_cast<unsigned>(reg::value(reg::Key::deco_swamp));
}

static_assert(static_cast<int>(MAX_COAST) == reg::entry(reg::Key::deco_coast).maxValue);
void setCoast(unsigned stage)
{
    reg::set(reg::Key::deco_coast, static_cast<int>(std::min(stage, MAX_COAST)));
}

unsigned getCoast()
{
    return static_cast<unsigned>(reg::value(reg::Key::deco_coast));
}

float getCoastDensityFactor(unsigned stage)
{
    // (clumps are made for the swamp, whose presence reaches 1.4: a coast shows a share of them)
    switch(std::min(stage, MAX_COAST))
    {
        case 0: return 0.f;
        case 1: return 0.55f;
        case 2: return 0.95f;
        default: return 0.54f; // (stages 3 and 4: with the lake scale and the share saturating, about 40 percent of 2)
    }
}

void reportCoastStats(const std::array<unsigned, 5>& clumps, unsigned shoreNodes)
{
    state().coastClumps = clumps;
    state().coastShoreNodes = shoreNodes;
}

float getCoastLakeScale(unsigned shoreNodes)
{
    // A pond of 25 shore nodes keeps half, from 110 on the whole
    return 0.5f + 0.5f * swampSmooth(25.f, 110.f, static_cast<float>(shoreNodes));
}

unsigned countCoastClumps(const std::vector<SwampClump>& clumps, unsigned stage)
{
    const float f = getCoastDensityFactor(stage);
    unsigned n = 0;
    for(const SwampClump& c : clumps)
    {
        if(c.rim ? stage < COAST_RIM : false)
            continue;
        if(c.presence < f * (stage >= COAST_SCALED ? c.lake : 1.f))
            n++;
    }
    return n;
}

std::array<float, SWAMP_FLOATS> getCoastRimNodeProfile(unsigned ring, const std::array<float, VARIATION_FLOATS>& field)
{
    // Tufts of sedge and rush on the bank, a reed now and then, in groups (the field of the node) with gaps
    static constexpr std::array<float, 3> FALL = {{1.f, 0.65f, 0.3f}};
    const float group = 0.2f + 0.8f * swampSmooth(0.25f, 0.75f, field[3] + 0.3f * field[1]);
    const float f = FALL[std::min(ring, 2u)] * group;
    std::array<float, SWAMP_FLOATS> p = {{0.2f * f, 0.6f * f, 1.1f * f, 0.f}};
    p[3] = 1.1f * std::clamp(1.f + 0.2f * field[0], 0.75f, 1.3f);
    return p;
}

bool isCoastShown(const graphicsMod::frame::FrameContext& context)
{
    return isShown(context) && static_cast<unsigned>(reg::value(reg::Key::deco_coast)) > 0
           && !reg::isFailed(reg::Key::deco_coast);
}

float getSwampDensityFactor(unsigned stage)
{
    switch(std::min(stage, MAX_SWAMP))
    {
        case 0: return 0.f;
        case 1: return 1.f;
        default: return 1.4f;
    }
}

bool isSwampShown(const graphicsMod::frame::FrameContext& context)
{
    return isShown(context) && static_cast<unsigned>(reg::value(reg::Key::deco_swamp)) > 0
           && !reg::isFailed(reg::Key::deco_swamp);
}

std::array<float, SWAMP_FLOATS> getSwampNodeProfile(SwampPlace place, float landDistance, float swampShare,
                                                    const std::array<float, VARIATION_FLOATS>& field)
{
    std::array<float, SWAMP_FLOATS> p{};
    // (where the swamp blends into open water the plants end sooner than the color: none below a share of 0.3)
    const float s = swampSmooth(0.3f, 0.9f, swampShare);
    if(s <= 0.f)
        return p;
    float height = 1.f;
    switch(place)
    {
        case SwampPlace::Land:
            // (the wet rim of the land next to the swamp: sedges, some rushes, a reed now and then)
            p = {{0.05f * s, 0.2f * s, 0.45f * s, 0.f}};
            height = 0.85f;
            break;
        case SwampPlace::Shore:
            p = {{0.7f * s, 0.65f * s, 0.5f * s, 0.f}};
            height = 0.95f;
            break;
        case SwampPlace::Water:
        {
            // (the belt of reeds along the land, sparser towards the open water; a few islands of reeds further out
            // where the field of the flowers is high, none far out)
            const float rim = 1.f - swampSmooth(0.3f, 1.8f, landDistance);
            const float islands =
              0.25f * swampSmooth(0.65f, 0.9f, field[3]) * (1.f - swampSmooth(2.f, 3.5f, landDistance));
            p = {{s * std::max(0.95f * rim, islands), s * 0.45f * (1.f - swampSmooth(0.8f, 2.f, landDistance)),
                  s * 0.12f * (1.f - swampSmooth(0.4f, 1.2f, landDistance)), 0.f}};
            height = 0.9f + 0.2f * rim;
            break;
        }
    }
    // Clumps and small gaps from the large scale variation: denser and sparser stretches, here and there open water
    const float f =
      std::clamp(1.f + 0.55f * field[1], 0.35f, 1.6f) * (1.f - 0.85f * swampSmooth(0.55f, 0.9f, field[2]));
    for(unsigned i = 0; i < 3; i++)
        p[i] *= f;
    p[3] = height * std::clamp(1.f + 0.2f * field[0], 0.75f, 1.3f);
    return p;
}

std::array<float, SWAMP_FLOATS> getCoastNodeProfile(SwampPlace place, float landDistance,
                                                    const std::array<float, VARIATION_FLOATS>& field)
{
    // Groups along the shore, a third of the shore bare: the swamp profile with a narrower belt (the distance counts
    // double) and its density scaled by the field of the node (its flower field: where it is high, the reeds grow)
    const float group = 0.25f + 0.75f * swampSmooth(0.3f, 0.8f, field[3] + 0.3f * field[1]);
    std::array<float, SWAMP_FLOATS> p = getSwampNodeProfile(place, 1.2f * landDistance, 1.f, field);
    // No islands of reeds far out (they stood in the open water, 100 px and more from the bank): the belt in the water
    // ends within about 1.5 nodes
    const float water = place == SwampPlace::Water ? 1.f - swampSmooth(0.6f, 1.3f, landDistance) : 1.f;
    for(unsigned i = 0; i < 3; i++)
        p[i] *= group * water;
    return p;
}

void addSwampClumps(std::vector<SwampClump>& clumps, unsigned triangle,
                    const std::array<std::array<float, SWAMP_FLOATS>, 3>& corners, unsigned saltOffset)
{
    float most = 0.f;
    for(const auto& c : corners)
        most = std::max(most, c[0] + c[1] + c[2]);
    if(most <= 0.f)
        return;
    const float maxFactor = getSwampDensityFactor(MAX_SWAMP);
    constexpr unsigned n = SWAMP_SLOTS_SIDE;
    // One place in each small triangle (upright ones: i + j < n, upside down ones: i + j < n - 1)
    struct Place
    {
        float b0, b1, stand;
    };
    std::array<Place, n * n> places{};
    for(unsigned i = 0, slot = 0; i < n; i++)
    {
        for(unsigned j = 0; i + j < n; j++)
        {
            for(unsigned down = 0; down < 2; down++)
            {
                if(down == 1 && i + j + 1 >= n)
                    continue;
                const unsigned salt = 200u + slot * 8u + saltOffset;
                float u = getNodeRandom(triangle, salt, 0), v = getNodeRandom(triangle, salt, 1);
                if(u + v > 1.f)
                {
                    u = 1.f - u;
                    v = 1.f - v;
                }
                places[slot].b0 = down == 0 ? (static_cast<float>(i) + u) / n : (static_cast<float>(i + 1) - u) / n;
                places[slot].b1 = down == 0 ? (static_cast<float>(j) + v) / n : (static_cast<float>(j + 1) - v) / n;
                slot++;
            }
        }
    }
    // The clumps gather in stands around two random centres per triangle with small gaps between them (the mean over
    // the places stays 1: the density is kept)
    float sum = 0.f;
    for(Place& pl : places)
    {
        float nearOther = 0.f;
        for(unsigned k = 0; k < 2; k++)
        {
            float c0 = getNodeRandom(triangle, 190u + k + saltOffset, 0),
                  c1 = getNodeRandom(triangle, 190u + k + saltOffset, 1);
            if(c0 + c1 > 1.f)
            {
                c0 = 1.f - c0;
                c1 = 1.f - c1;
            }
            const float d0 = pl.b0 - c0, d1 = pl.b1 - c1;
            nearOther = std::max(nearOther, std::exp(-(d0 * d0 + d1 * d1 + d0 * d1) / 0.06f));
        }
        pl.stand = 0.3f + nearOther;
        sum += pl.stand;
    }
    for(unsigned slot = 0; slot < places.size(); slot++)
    {
        const unsigned salt = 200u + slot * 8u + saltOffset;
        const float b0 = places[slot].b0, b1 = places[slot].b1;
        const float b2 = std::max(0.f, 1.f - b0 - b1);
        std::array<float, SWAMP_FLOATS> d{};
        for(unsigned k = 0; k < SWAMP_FLOATS; k++)
            d[k] = b0 * corners[0][k] + b1 * corners[1][k] + b2 * corners[2][k];
        const float plants = d[0] + d[1] + d[2];
        const float total = plants * places[slot].stand * static_cast<float>(places.size()) / sum;
        if(total <= 0.f)
            continue;
        const float presence = getNodeRandom(triangle, salt, 2) / total;
        if(presence >= maxFactor)
            continue;
        SwampClump c;
        c.triangle = triangle;
        c.b0 = b0;
        c.b1 = b1;
        const float pick = getNodeRandom(triangle, salt, 3) * plants;
        c.kind = pick < d[0] ? SwampPlant::Reed : (pick < d[0] + d[1] ? SwampPlant::Rush : SwampPlant::Sedge);
        const float h = getNodeRandom(triangle, salt, 4);
        // (now and then a clump clearly taller than its neighbours)
        c.height = SWAMP_HEIGHT_PX[static_cast<unsigned>(c.kind)] * d[3] * (0.8f + 0.4f * h)
                   * (getNodeRandom(triangle, salt, 5) > 0.93f ? 1.2f : 1.f);
        for(unsigned k = 0; k < 4; k++)
            c.random[k] = getNodeRandom(triangle, salt + 6u + k / 2u, 6u + k);
        c.presence = presence;
        clumps.push_back(c);
    }
}

std::array<float, 3> getSwampClumpExtent(SwampPlant kind, float height)
{
    switch(kind)
    {
        case SwampPlant::Reed: return {{1.5f + 0.7f * height, height + 2.f, 2.5f}};
        case SwampPlant::Rush: return {{2.f + 0.55f * height, height + 1.f, 2.5f}};
        default: return {{1.5f + 1.2f * height, height + 1.f, 2.5f}};
    }
}

const char* getSwampVertexShader()
{
    return SWAMP_VERTEX_SHADER;
}

const char* getSwampFragmentShader()
{
    return SWAMP_FRAGMENT_SHADER;
}

void reportSwampFrame(unsigned clumps, double cpuMs)
{
    state().swampClumps = clumps;
    state().swampCpuMs = cpuMs;
}

static_assert(sizeof(SwampVertex) == 13 * sizeof(float), "SwampVertex is read as a packed client array");

void drawSwamp(const graphicsMod::frame::FrameContext& context, const std::vector<SwampVertex>& vertices,
               float shadeScale)
{
    if(vertices.size() < 4 || !isSwampShown(context))
        return;
    const GLuint program = getSwampProgram();
    if(!program)
        return;
    State& s = state();
    const size_t quads = vertices.size() / 4;
    if(s.swampIndices.size() < quads * 6)
    {
        const size_t have = s.swampIndices.size() / 6;
        s.swampIndices.resize(quads * 6);
        for(size_t q = have; q < quads; q++)
        {
            const auto v = static_cast<unsigned>(q * 4);
            // (counter clockwise on the screen: RttR culls back faces)
            const std::array<unsigned, 6> tri = {{v, v + 2, v + 1, v + 1, v + 2, v + 3}};
            std::copy(tri.begin(), tri.end(), s.swampIndices.begin() + static_cast<std::ptrdiff_t>(q * 6));
        }
    }
    glUseProgram(program);
    glUniform1f(s.swampShadeScale, shadeScale);
    const double t = getTime();
    // (reeds are taller and more pliant than the grass: they sway a little further)
    glUniform3f(s.swampWind, getPhase(t, WIND_PERIOD_S), getPhase(t, GUST_PERIOD_S),
                getWind() ? 1.4f * WIND_SWAY : 0.f);
    GLint prevBuffer = 0, prevElements = 0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuffer);
    glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &prevElements);
    // (the vertices in one copy in a buffer object, see streamArrays)
    const graphicsMod::streamArrays::Upload stream(vertices.data(), vertices.size() * sizeof(SwampVertex));
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    constexpr GLsizei stride = sizeof(SwampVertex);
    const SwampVertex& v0 = vertices.front();
    glVertexPointer(2, GL_FLOAT, stride, stream.at(&v0.x));
    glColorPointer(3, GL_FLOAT, stride, stream.at(&v0.r));
    glTexCoordPointer(2, GL_FLOAT, stride, stream.at(&v0.x));
    glClientActiveTexture(GL_TEXTURE1);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glTexCoordPointer(4, GL_FLOAT, stride, stream.at(&v0.rootX));
    glClientActiveTexture(GL_TEXTURE2);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glTexCoordPointer(4, GL_FLOAT, stride, stream.at(v0.random.data()));
    glClientActiveTexture(GL_TEXTURE0);
    const GLboolean alphaTest = glIsEnabled(GL_ALPHA_TEST);
    if(alphaTest)
        glDisable(GL_ALPHA_TEST);
    glBlendFuncSeparate(GL_ONE, GL_SRC_ALPHA, GL_ZERO, GL_ONE);
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(quads * 6), GL_UNSIGNED_INT, s.swampIndices.data());
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if(alphaTest)
        glEnable(GL_ALPHA_TEST);
    for(const GLenum unit : {GL_TEXTURE1, GL_TEXTURE2})
    {
        glClientActiveTexture(unit);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    }
    glClientActiveTexture(GL_TEXTURE0);
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(prevBuffer));
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLuint>(prevElements));
    glUseProgram(0);
}

} // namespace graphicsMod::groundDecoration
