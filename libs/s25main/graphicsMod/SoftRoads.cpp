// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SoftRoads.h"
#include "CaptureMask.h"
#include "Register.h"
#include "graphicsMod/core/DevConfig.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/core/RoundedPath.h"
#include "graphicsMod/core/WorldNoise.h"
#include "graphicsMod/frame/FrameContext.h"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <numeric>
#include <stdexcept>
#include <utility>

namespace graphicsMod::softRoads {
namespace reg = graphicsMod::reg;

namespace {
    // GLSL 1.20 with the fixed function inputs, see Vertex
    const graphicsMod::glsl::Source VERTEX_SHADER("terrain/SoftRoads.vert.glsl");

    // Distance of the pixel from the route of the road (straight piece, rounded bends, round caps), a soft irregular
    // edge from world noise, and the material: all positions in ground pixels (y times uGroundY), fixed to the world
    // and wrapping with the map (noise lattices and cells with a whole number across it).
    const graphicsMod::glsl::Source FRAGMENT_SHADER("terrain/SoftRoads.frag.glsl");

    /// Noise layers: fine fraying of the edge (about 3.5 ground pixels), slow wandering of the width (20), patches of
    /// the ground (9), grain (1.4), wandering of the band to both sides (30, 34: about half a node), grass growing
    /// in (5.5). Rotations as in the water and lava shaders: no common axis.
    struct NoiseLayer
    {
        float cellSize;
        std::array<float, 2> rotation;
    };
    // BEGIN ROADS NOISE (parsed by external benchmarks)
    constexpr std::array<NoiseLayer, 7> NOISE_LAYERS = {{
      {3.5f, {{1.f, 2.f}}},
      {20.f, {{-2.f, 3.f}}},
      {9.f, {{2.f, 3.f}}},
      {1.4f, {{-1.f, 3.f}}},
      {30.f, {{1.f, 4.f}}},
      {34.f, {{-3.f, 2.f}}},
      {5.5f, {{2.f, -1.f}}},
    }};
    /// Brightening of the packed earth making up for its ruts and edge (the mean stays that of the original texture)
    constexpr float EARTH_GAIN = 0.06f;
    // END ROADS NOISE

    /// Grass fringe (greenland), dust (wasteland), snow (winter): color and strength
    // BEGIN ROADS FRINGE (parsed by external benchmarks)
    constexpr std::array<std::array<float, 4>, 3> FRINGES = {{
      {{0.30f, 0.42f, 0.10f, 0.35f}},
      {{0.55f, 0.50f, 0.42f, 0.30f}},
      {{0.80f, 0.84f, 0.90f, 0.20f}},
    }};
    // END ROADS FRINGE

    struct Program
    {
        gl::Program program;
        GLint period = -1, groundY = -1, base = -1, rot = -1, pxPerWorld = -1, shadeScale = -1, halfWidth = -1,
              detail = -1, style = -1, dry = -1, dark = -1, mid = -1, light = -1, fringe = -1, earthGain = -1,
              wild = -1, holes = -1;
    };

    /// The quads of the last frame drawn and what they were built from: built and uploaded again only when that
    /// changed (devConfig ROAD_CACHE)
    struct Kept
    {
        std::vector<Segment> segments;
        std::vector<Vec2> fixedNodes;
        size_t numGroups = 0;
        float maxDeviation = 0.f, halfExtent = 0.f;
        /// The pieces of known groups by group, the quads in their order
        std::vector<Segment> sorted;
        Quads built;
        bool isValid = false;
        gl::Buffer buffer;
        bool isUploaded = false;
        unsigned differences = 0;

        bool isFor(const std::vector<Segment>& otherSegments, const std::vector<Vec2>& otherFixed,
                   size_t otherNumGroups, float otherMaxDeviation, float otherHalfExtent) const
        {
            const auto sameBits = [](const auto& a, const auto& b) {
                return a.size() == b.size() && math::isSameBits(a.data(), b.data(), a.size());
            };
            return isValid && numGroups == otherNumGroups && math::isSameBits(&maxDeviation, &otherMaxDeviation, 1)
                   && math::isSameBits(&halfExtent, &otherHalfExtent, 1) && sameBits(segments, otherSegments)
                   && sameBits(fixedNodes, otherFixed);
        }
    };
    // (compared bit for bit: no padding)
    static_assert(sizeof(Segment) == 7 * sizeof(float), "Segment is compared as bytes");
    static_assert(sizeof(Vec2) == 2 * sizeof(float), "Vec2 is compared as bytes");

    struct State
    {
        std::string error;
        Program prog;
        Stats stats;
        double cpuMs = 0.;
        Kept kept;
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
        s.prog = Program{};
        s.kept = Kept{};
    }

    /// Program for the current GL context, created on first use. nullptr if the driver lacks something.
    const Program* getProgram()
    {
        State& s = state();
        if(s.prog.program.isValid() || reg::isFailed(reg::Key::roads))
            return s.prog.program.isValid() ? &s.prog : nullptr;
        try
        {
            graphicsMod::fallback::require(glCreateShader && glUseProgram && glClientActiveTexture
                                             && glBlendFuncSeparate,
                                           "OpenGL shaders (2.0) are not available");
            Program& p = s.prog;
            p.program =
              graphicsMod::glProgram::build(VERTEX_SHADER.text(), getFragmentShader(), "soft roads shader (vertex)",
                                            "soft roads shader (fragment)", "soft roads shader (link)");
            const GLuint program = p.program.get();
            p.period = glGetUniformLocation(program, "uPeriod");
            p.groundY = glGetUniformLocation(program, "uGroundY");
            p.base = glGetUniformLocation(program, "uBase");
            p.rot = glGetUniformLocation(program, "uRot");
            p.pxPerWorld = glGetUniformLocation(program, "uPxPerWorld");
            p.shadeScale = glGetUniformLocation(program, "uShadeScale");
            p.halfWidth = glGetUniformLocation(program, "uHalfWidth");
            p.detail = glGetUniformLocation(program, "uDetail");
            p.style = glGetUniformLocation(program, "uStyle");
            p.dry = glGetUniformLocation(program, "uDry");
            p.dark = glGetUniformLocation(program, "uDark");
            p.mid = glGetUniformLocation(program, "uMid");
            p.light = glGetUniformLocation(program, "uLight");
            p.fringe = glGetUniformLocation(program, "uFringe");
            p.earthGain = glGetUniformLocation(program, "uEarthGain");
            p.wild = glGetUniformLocation(program, "uWild");
            p.holes = glGetUniformLocation(program, "uHoles");
            LOG.write("Soft roads shader ready\n");
        } catch(const std::exception& e)
        {
            reg::fail(reg::Key::roads, e.what());
            s.error = e.what();
            LOG.write("Soft roads shader is not available, drawing the original roads: %1%\n") % s.error;
            return nullptr;
        }
        return &s.prog;
    }

    Vec2 sub(const Vec2& a, const Vec2& b) { return {{a[0] - b[0], a[1] - b[1]}}; }
    Vec2 normalized(const Vec2& a)
    {
        const float l = math::length(a);
        return l > 0.f ? Vec2{{a[0] / l, a[1] / l}} : Vec2{{0.f, 0.f}};
    }
    bool lessPos(const Vec2& a, const Vec2& b) { return a[0] < b[0] || (a[0] == b[0] && a[1] < b[1]); }

    /// One end of a piece: mode, arc center and radius, split normal (towards this piece)
    struct End
    {
        float mode = END_CAP;
        Vec2 center = {{0.f, 0.f}};
        float radius = 0.f;
        Vec2 split = {{0.f, 0.f}};
        float deviation = 0.f;
    };

    /// The end of a piece at `node` (its other end `own`) continuing into a piece to `other`
    End makeEnd(const Vec2& node, const Vec2& own, const Vec2& other, float maxDeviation)
    {
        End end;
        // Split normal from the canonical order of both ends, so both pieces get exactly opposite normals
        const bool ownFirst = !lessPos(other, own);
        const Vec2& p = ownFirst ? own : other;
        const Vec2& q = ownFirst ? other : own;
        const Vec2 up = normalized(sub(p, node)), uq = normalized(sub(q, node));
        const Vec2 n = normalized(sub(up, uq));
        if(n[0] == 0.f && n[1] == 0.f)
            return end;
        end.split = ownFirst ? n : Vec2{{-n[0], -n[1]}};
        end.mode = END_SPLIT;
        // The corner is the same for both pieces
        const roundedPath::Corner corner = roundedPath::makeCornerWithin(node, own, other, maxDeviation);
        if(corner.rounded)
        {
            end.mode = END_ARC;
            end.center = corner.center;
            end.radius = corner.radius;
            end.deviation = roundedPath::getDeviation(corner);
        }
        return end;
    }
} // namespace

void setEnabled(bool enabled)
{
    reg::set(reg::Key::roads, enabled ? 1 : 0);
}

bool isEnabled()
{
    return (reg::value(reg::Key::roads) != 0);
}

static_assert(static_cast<int>(MAX_ROUND) == reg::entry(reg::Key::roads_round).maxValue);
void setRound(unsigned round)
{
    reg::set(reg::Key::roads_round, static_cast<int>(std::min(round, MAX_ROUND)));
}

unsigned getRound()
{
    return static_cast<unsigned>(reg::value(reg::Key::roads_round));
}

float getMaxDeviation(unsigned round)
{
    switch(std::min(round, MAX_ROUND))
    {
        case 0: return 0.f;
        case 2: return 4.5f;
        default: return 2.5f;
    }
}

static_assert(static_cast<int>(MAX_DETAIL) == reg::entry(reg::Key::roads_detail).maxValue);
void setDetail(unsigned detail)
{
    reg::set(reg::Key::roads_detail, static_cast<int>(std::min(detail, MAX_DETAIL)));
}

unsigned getDetail()
{
    return static_cast<unsigned>(reg::value(reg::Key::roads_detail));
}

float getDetailFactor(unsigned detail)
{
    switch(std::min(detail, MAX_DETAIL))
    {
        case 0: return 0.55f;
        case 2: return 1.45f;
        default: return 1.f;
    }
}

static_assert(static_cast<int>(MAX_WILD) == reg::entry(reg::Key::roads_wild).maxValue);
void setWild(unsigned wild)
{
    reg::set(reg::Key::roads_wild, static_cast<int>(std::min(wild, MAX_WILD)));
}

unsigned getWild()
{
    return static_cast<unsigned>(reg::value(reg::Key::roads_wild));
}

float getWildFactor(unsigned wild)
{
    switch(std::min(wild, MAX_WILD))
    {
        case 0: return 0.f;
        case 1: return 0.45f;
        case 3: return 1.2f;
        case 4: return 1.5f;
        default: return 0.8f;
    }
}

void setHoles(bool holes)
{
    reg::set(reg::Key::roads_holes, holes ? 1 : 0);
}

bool getHoles()
{
    return (reg::value(reg::Key::roads_holes) != 0);
}

bool isAvailable()
{
#ifdef RTTR_SOFT_ROADS
    return true;
#else
    return false;
#endif
}

bool isShown(const graphicsMod::frame::FrameContext& context)
{
    return isAvailable() && (reg::value(reg::Key::roads) != 0) && !reg::isFailed(reg::Key::roads)
           && context.isLookActive() && !captureMask::isActive();
}

Palette makePalette(const std::vector<std::array<uint8_t, 4>>& pixels)
{
    std::vector<std::pair<float, std::array<float, 3>>> px;
    px.reserve(pixels.size());
    for(const auto& c : pixels)
    {
        if(c[3] == 0)
            continue;
        const std::array<float, 3> rgb = {{c[0] / 255.f, c[1] / 255.f, c[2] / 255.f}};
        px.emplace_back(0.299f * rgb[0] + 0.587f * rgb[1] + 0.114f * rgb[2], rgb);
    }
    Palette res;
    if(px.empty())
        return res;
    // (stable: equal brightness keeps the order of the pixels, the result is the same on every platform)
    std::stable_sort(px.begin(), px.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    const auto mean = [&](size_t from, size_t to) {
        std::array<float, 3> m = {{0.f, 0.f, 0.f}};
        for(size_t i = from; i < to; i++)
            for(unsigned c = 0; c < 3; c++)
                m[c] += px[i].second[c];
        for(float& v : m)
            v /= static_cast<float>(std::max<size_t>(to - from, 1));
        return m;
    };
    const size_t third = std::max<size_t>(px.size() / 3, 1);
    res.dark = mean(0, third);
    res.mid = mean(0, px.size());
    res.light = mean(px.size() - third, px.size());
    return res;
}

Quads buildQuads(const std::vector<Segment>& segments, const std::vector<Vec2>& fixedNodes, float maxDeviation,
                 float halfExtent)
{
    std::vector<std::array<Vec2, 2>> legs;
    legs.reserve(segments.size());
    for(const Segment& seg : segments)
        legs.push_back({{seg.from, seg.to}});
    const std::vector<std::array<int, 2>> next = roundedPath::findContinuations(legs);
    std::vector<Vec2> fixed = fixedNodes;
    std::sort(fixed.begin(), fixed.end(), lessPos);
    const auto isFixed = [&](const Vec2& pos) {
        const auto it = std::lower_bound(fixed.begin(), fixed.end(), pos, lessPos);
        return it != fixed.end() && (*it)[0] == pos[0] && (*it)[1] == pos[1];
    };
    Stats st;
    std::vector<Vertex> quads;
    quads.reserve(segments.size() * 4);
    for(unsigned i = 0; i < segments.size(); i++)
    {
        const Segment& seg = segments[i];
        const Vec2 d = sub(seg.to, seg.from);
        const float len = math::length(d);
        if(!(len > 0.f))
            continue;
        st.segments++;
        std::array<End, 2> ends;
        for(unsigned e = 0; e < 2; e++)
        {
            const int j = next[i][e];
            const Vec2& node = legs[i][e];
            if(j < 0 || isFixed(node))
                continue;
            const Vec2& other = legs[j][0] == node ? legs[j][1] : legs[j][0];
            ends[e] = makeEnd(node, legs[i][1 - e], other, maxDeviation);
            // (each bend is seen from both pieces: count it once)
            if(static_cast<int>(i) < j)
            {
                st.bends++;
                if(ends[e].mode == END_ARC)
                {
                    st.rounded++;
                    st.maxDeviation = std::max(st.maxDeviation, ends[e].deviation);
                }
            }
        }
        const Vec2 u = {{d[0] / len, d[1] / len}};
        const Vec2 n = {{-u[1], u[0]}};
        const float across = halfExtent + std::max(ends[0].deviation, ends[1].deviation);
        const auto corner = [&](float along, float side) {
            // (shading linear along the piece like the original strip, continued beyond the nodes)
            const float shade = seg.shade1 + (seg.shade2 - seg.shade1) * along / len;
            Vertex v;
            v.x = seg.from[0] + u[0] * along + n[0] * side * across;
            v.y = seg.from[1] + u[1] * along + n[1] * side * across;
            v.r = v.g = v.b = shade;
            v.nodes = {{seg.from[0], seg.from[1], seg.to[0], seg.to[1]}};
            v.end0 = {{ends[0].center[0], ends[0].center[1], ends[0].radius, ends[0].mode}};
            v.end1 = {{ends[1].center[0], ends[1].center[1], ends[1].radius, ends[1].mode}};
            v.split = {{ends[0].split[0], ends[0].split[1], ends[1].split[0], ends[1].split[1]}};
            return v;
        };
        // (corners in the order of the waterway quads: right, left at the start, left, right at the end)
        quads.push_back(corner(-halfExtent, -1.f));
        quads.push_back(corner(-halfExtent, 1.f));
        quads.push_back(corner(len + halfExtent, 1.f));
        quads.push_back(corner(len + halfExtent, -1.f));
    }
    return {std::move(quads), st};
}

static_assert(sizeof(Vertex) == 21 * sizeof(float), "Vertex is read as a packed client array");

void draw(const graphicsMod::frame::FrameContext& context, const std::vector<Segment>& segments,
          const std::vector<Vec2>& fixedNodes, const std::vector<Group>& groups, const std::array<float, 2>& periodPx,
          float shadeScale)
{
    State& s = state();
    s.stats = Stats{};
    if(segments.empty() || !isShown(context) || periodPx[0] <= 0 || periodPx[1] <= 0)
        return;
    const Program* prog = getProgram();
    if(!prog)
        return;
    const auto start = std::chrono::steady_clock::now();
    // Screen pixels per world pixel from the current matrices (zoom, GUI scale) and the viewport
    std::array<GLfloat, 16> projection, modelview;
    std::array<GLint, 4> viewport;
    glGetFloatv(GL_PROJECTION_MATRIX, projection.data());
    glGetFloatv(GL_MODELVIEW_MATRIX, modelview.data());
    glGetIntegerv(GL_VIEWPORT, viewport.data());
    const float pxPerWorld = std::abs(projection[0] * modelview[0]) * viewport[2] * 0.5f;
    if(!(pxPerWorld > 0.f))
        return;
    const float fp = 1.f / pxPerWorld;
    // (reach of the band: widest edge, wandering to the side, soft edge)
    const float wild = getWildFactor(getWild());
    const float halfExtent =
      HALF_WIDTH * (1.12f + 0.2f * wild) + 0.6f + 1.3f * wild + std::max(0.75f, 0.9f * fp) + 0.5f;
    const float maxDeviation = getMaxDeviation(getRound());
    const devConfig::Mode cache = devConfig::get().roadCache;
    Kept& kept = s.kept;
    const bool isKept =
      cache != devConfig::Mode::Off && kept.isFor(segments, fixedNodes, groups.size(), maxDeviation, halfExtent);
    if(!isKept || cache == devConfig::Mode::Check)
    {
        // Pieces by group (stable: the same order every frame), quads built for all together so bends between groups
        // (e.g. a road going onto a mountain) are rounded too
        std::vector<unsigned> order(segments.size());
        std::iota(order.begin(), order.end(), 0u);
        std::stable_sort(order.begin(), order.end(),
                         [&](unsigned a, unsigned b) { return segments[a].group < segments[b].group; });
        std::vector<Segment> sorted;
        sorted.reserve(segments.size());
        for(const unsigned i : order)
        {
            if(segments[i].group < groups.size())
                sorted.push_back(segments[i]);
        }
        Quads built = buildQuads(sorted, fixedNodes, maxDeviation, halfExtent);
        if(isKept)
        {
            const std::vector<Vertex>& a = built.vertices;
            const std::vector<Vertex>& b = kept.built.vertices;
            if(a.size() != b.size() || !math::isSameBits(a.data(), b.data(), a.size()))
                std::fprintf(stderr, "softRoads: kept quads differ (%u)\n", ++kept.differences);
        } else
        {
            kept.segments = segments;
            kept.fixedNodes = fixedNodes;
            kept.numGroups = groups.size();
            kept.maxDeviation = maxDeviation;
            kept.halfExtent = halfExtent;
            kept.sorted = std::move(sorted);
            kept.built = std::move(built);
            kept.isValid = true;
            kept.isUploaded = false;
        }
    }
    const std::vector<Segment>& sorted = kept.sorted;
    s.stats = kept.built.stats;
    const std::vector<Vertex>& quads = kept.built.vertices;
    if(quads.empty())
        return;

    glUseProgram(prog->program.get());
    const std::array<float, 2> ground = {{periodPx[0], periodPx[1] * frame::GROUND_Y_SCALE}};
    glUniform2f(prog->period, ground[0], ground[1]);
    glUniform1f(prog->groundY, frame::GROUND_Y_SCALE);
    std::array<float, NOISE_LAYERS.size() * 2> base, rot;
    for(unsigned k = 0; k < NOISE_LAYERS.size(); k++)
    {
        const std::array<float, 2> b = worldNoise::getBase(NOISE_LAYERS[k].cellSize, NOISE_LAYERS[k].rotation, ground);
        base[k * 2] = b[0];
        base[k * 2 + 1] = b[1];
        rot[k * 2] = NOISE_LAYERS[k].rotation[0];
        rot[k * 2 + 1] = NOISE_LAYERS[k].rotation[1];
    }
    glUniform2fv(prog->base, static_cast<GLsizei>(NOISE_LAYERS.size()), base.data());
    glUniform2fv(prog->rot, static_cast<GLsizei>(NOISE_LAYERS.size()), rot.data());
    glUniform1f(prog->earthGain, EARTH_GAIN);
    glUniform1f(prog->wild, wild);
    glUniform1f(prog->holes, getHoles() ? 1.f : 0.f);
    glUniform1f(prog->pxPerWorld, pxPerWorld);
    glUniform1f(prog->shadeScale, shadeScale);
    glUniform1f(prog->halfWidth, HALF_WIDTH);
    glUniform1f(prog->detail, getDetailFactor(getDetail()));

    GLint prevBuffer = 0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuffer);
    // Quads kept from the last frame come from a buffer object, uploaded once while they stay the same; new ones (a
    // moving view) are sent as client arrays, so the buffer is not allocated again in every frame
    const bool fromBuffer = isKept && glGenBuffers && glBufferData;
    if(fromBuffer && !kept.buffer.isValid())
    {
        kept.buffer.create();
        kept.isUploaded = false;
    }
    glBindBuffer(GL_ARRAY_BUFFER, fromBuffer ? kept.buffer.get() : 0);
    if(fromBuffer && !kept.isUploaded)
    {
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(quads.size() * sizeof(Vertex)), quads.data(),
                     GL_STATIC_DRAW);
        kept.isUploaded = true;
    }
    const auto at = [&](size_t offset) -> const void* {
        return fromBuffer ? reinterpret_cast<const void*>(offset) :
                            reinterpret_cast<const char*>(quads.data()) + offset;
    };
    constexpr GLsizei stride = sizeof(Vertex);
    glVertexPointer(2, GL_FLOAT, stride, at(offsetof(Vertex, x)));
    glColorPointer(3, GL_FLOAT, stride, at(offsetof(Vertex, r)));
    glTexCoordPointer(4, GL_FLOAT, stride, at(offsetof(Vertex, nodes)));
    const std::array<std::pair<GLenum, const void*>, 3> units = {{{GL_TEXTURE1, at(offsetof(Vertex, end0))},
                                                                  {GL_TEXTURE2, at(offsetof(Vertex, end1))},
                                                                  {GL_TEXTURE3, at(offsetof(Vertex, split))}}};
    for(const auto& unit : units)
    {
        glClientActiveTexture(unit.first);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glTexCoordPointer(4, GL_FLOAT, stride, unit.second);
    }
    glClientActiveTexture(GL_TEXTURE0);
    // Coverage in alpha over what is drawn, the alpha of the target stays; no alpha test (soft edges)
    const GLboolean alphaTest = glIsEnabled(GL_ALPHA_TEST);
    if(alphaTest)
        glDisable(GL_ALPHA_TEST);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    // One draw call per group (its look in the uniforms); the quads are in the order of `sorted`
    size_t first = 0;
    size_t segIdx = 0;
    while(segIdx < sorted.size())
    {
        const unsigned group = sorted[segIdx].group;
        size_t count = 0;
        for(; segIdx < sorted.size() && sorted[segIdx].group == group; segIdx++)
        {
            const Vec2 d = sub(sorted[segIdx].to, sorted[segIdx].from);
            if(math::length(d) > 0.f)
                count++;
        }
        const Group& g = groups[group];
        const auto set3 = [](GLint loc, const std::array<float, 3>& c) { glUniform3f(loc, c[0], c[1], c[2]); };
        set3(prog->dark, g.palette.dark);
        set3(prog->mid, g.palette.mid);
        set3(prog->light, g.palette.light);
        const auto& fr = FRINGES[static_cast<unsigned>(g.landscape)];
        glUniform4f(prog->fringe, fr[0], fr[1], fr[2], fr[3]);
        glUniform1f(prog->style, static_cast<float>(static_cast<unsigned>(g.style)));
        glUniform1f(prog->dry, g.landscape == Landscape::Wasteland ? 1.f : 0.f);
        if(count > 0)
            glDrawArrays(GL_QUADS, static_cast<GLint>(first), static_cast<GLsizei>(count * 4));
        first += count * 4;
    }
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if(alphaTest)
        glEnable(GL_ALPHA_TEST);
    for(const auto& unit : units)
    {
        glClientActiveTexture(unit.first);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    }
    glClientActiveTexture(GL_TEXTURE0);
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(prevBuffer));
    glUseProgram(0);
    s.cpuMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

const char* getVertexShader()
{
    return VERTEX_SHADER;
}

const char* getFragmentShader()
{
    // The functions of the world noise go right after the #version line
    static graphicsMod::glsl::Joined source([] {
        std::string s = FRAGMENT_SHADER.text();
        s.insert(s.find('\n') + 1, worldNoise::getGlsl());
        return s;
    });
    return source.text();
}

Info getInfo()
{
    const State& s = state();
    Info info;
    info.available = isAvailable();
    info.enabled = isEnabled();
    info.round = getRound();
    info.detail = getDetail();
    info.wild = getWild();
    info.holes = getHoles();
    info.failed = reg::isFailed(reg::Key::roads);
    info.error = s.error;
    info.stats = s.stats;
    info.cpuMs = s.cpuMs;
    return info;
}

} // namespace graphicsMod::softRoads
