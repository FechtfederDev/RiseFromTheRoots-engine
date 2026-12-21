// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/lavafoot/LavaFoot.h"
#include "RTTR_Assert.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "world/GameWorldBase.h"
#include "gameData/TerrainDesc.h"
#include "s25util/Log.h"
#include <algorithm>
#include <stdexcept>
#include <vector>

namespace graphicsMod::lavaFoot {

namespace {
    /// Triangles around a node; with two or fewer of lava the node is the shore, with five the object stands in the
    /// melt
    constexpr unsigned NUM_TRIANGLES = 6;
    constexpr unsigned SHORE_TRIANGLES = 2;
    constexpr unsigned FULL_TRIANGLES = 5;
    /// Radius in nodes around an object over which the share of lava is averaged
    constexpr unsigned SMOOTH_RADIUS = 2;
    /// Radius of the ring around the lower edge of the body and the width of its soft edge in world pixels (the same
    /// constants as in the fragment shader)
    constexpr float RING_RADIUS = 1.7f;
    constexpr float RING_SOFTNESS = 0.8f;

    /// The node of the object drawn now. Its strength is computed when it is asked for first: most objects never
    /// ask (they stand in no lava, the mask pass draws no lava).
    struct Current
    {
        const GameWorldBase* world = nullptr;
        MapPoint pt;
        bool isKnown = true;
        float strength = 0.f;
    };
    Current& current()
    {
        static Current c;
        return c;
    }

    /// The settings, found by their keys (nullptr without them)
    const reg::Entry* getSetting()
    {
        static const reg::Entry* const entry = reg::find(SETTING_KEY);
        return entry;
    }
    const reg::Entry* getRingSetting()
    {
        static const reg::Entry* const entry = reg::find(RING_KEY);
        return entry;
    }

    struct Gl
    {
        bool tried = false;
        gl::Program program;
        GLint uvRect = -1, uvPerWorld = -1, minAlpha = -1, strength = -1, ringStrength = -1, node = -1;
    };

    void releaseGl(bool /*contextCurrent*/);

    Gl& gl()
    {
        static Gl g;
        static const bool registered = (glContext::addReleaser(releaseGl), true);
        (void)registered;
        return g;
    }

    void releaseGl(bool /*contextCurrent*/) { gl() = Gl(); }

    const graphicsMod::glsl::Source VERTEX_SHADER("lavafoot/LavaFoot.vert.glsl");
    const graphicsMod::glsl::Source FRAGMENT_SHADER("lavafoot/LavaFoot.frag.glsl");

    bool ensureProgram(Gl& g)
    {
        if(g.tried)
            return g.program.isValid();
        g.tried = true;
        try
        {
            fallback::require(glCreateShader && glUseProgram && glUniform4f, "OpenGL 2.0 functions are missing");
            g.program = glProgram::build(VERTEX_SHADER, FRAGMENT_SHADER, "lava foot shader", "lava foot shader",
                                         "lava foot program");
        } catch(const std::exception& e)
        {
            if(const reg::Entry* const entry = getSetting())
                reg::fail(reg::keyOf(*entry), e.what());
            LOG.write("Rocks in the lava are drawn as before: %1%\n") % e.what();
            return false;
        }
        const GLuint program = g.program.get();
        glUseProgram(program);
        glUniform1i(glGetUniformLocation(program, "tex"), 0);
        g.uvRect = glGetUniformLocation(program, "uvRect");
        g.uvPerWorld = glGetUniformLocation(program, "uvPerWorld");
        g.minAlpha = glGetUniformLocation(program, "minAlpha");
        g.strength = glGetUniformLocation(program, "strength");
        g.ringStrength = glGetUniformLocation(program, "ringStrength");
        g.node = glGetUniformLocation(program, "node");
        glUseProgram(0);
        return true;
    }

    float getRingShare()
    {
        return static_cast<float>(std::min(getRingPercent(), MAX_PERCENT)) / static_cast<float>(MAX_PERCENT);
    }

    bool isOn()
    {
        const reg::Entry* const entry = getSetting();
        return entry && reg::value(reg::keyOf(*entry)) > 0 && !reg::isFailed(reg::keyOf(*entry));
    }
} // namespace

unsigned getRingPercent()
{
    const reg::Entry* const entry = getRingSetting();
    return entry && isOn() ? static_cast<unsigned>(std::max(0, reg::value(reg::keyOf(*entry)))) : 0u;
}

float getStrength(const unsigned numLavaTriangles)
{
    RTTR_Assert(numLavaTriangles <= NUM_TRIANGLES);
    if(numLavaTriangles <= SHORE_TRIANGLES)
        return 0.f;
    return std::min(1.f, static_cast<float>(numLavaTriangles - SHORE_TRIANGLES)
                           / static_cast<float>(FULL_TRIANGLES - SHORE_TRIANGLES));
}

float getStrength(const GameWorldBase& world, const MapPoint pt)
{
    unsigned numLava = 0;
    for(const DescIdx<TerrainDesc> t : world.getTerrainsAround(pt))
    {
        if(world.getDescription().get(t).kind == TerrainKind::Lava)
            numLava++;
    }
    return getStrength(numLava);
}

float getSmoothStrength(const GameWorldBase& world, const MapPoint pt)
{
    const std::vector<MapPoint> nodes = world.getPointsInRadiusWithCenter(pt, SMOOTH_RADIUS);
    float sum = 0.f;
    for(const MapPoint& node : nodes)
        sum += getStrength(world, node);
    return sum / static_cast<float>(nodes.size());
}

Quad getQuad(const frame::SpriteArrays& arrays)
{
    RTTR_Assert(arrays.vertices && arrays.texCoords);
    Quad q;
    q.x0 = q.x1 = arrays.vertices[0];
    q.y0 = q.y1 = arrays.vertices[1];
    q.u0 = q.u1 = arrays.texCoords[0];
    q.v0 = q.v1 = arrays.texCoords[1];
    for(unsigned i = 1; i < 4; i++)
    {
        const float x = arrays.vertices[i * 2], y = arrays.vertices[i * 2 + 1];
        const float u = arrays.texCoords[i * 2], v = arrays.texCoords[i * 2 + 1];
        if(x < q.x0)
        {
            q.x0 = x;
            q.u0 = u;
        } else if(x > q.x1)
        {
            q.x1 = x;
            q.u1 = u;
        }
        if(y < q.y0)
        {
            q.y0 = y;
            q.v0 = v;
        } else if(y > q.y1)
        {
            q.y1 = y;
            q.v1 = v;
        }
    }
    return q;
}

Quad extend(const Quad& quad, const float margin)
{
    RTTR_Assert(quad.x1 > quad.x0 && quad.y1 > quad.y0);
    const float duPerWorld = (quad.u1 - quad.u0) / (quad.x1 - quad.x0);
    const float dvPerWorld = (quad.v1 - quad.v0) / (quad.y1 - quad.y0);
    Quad q = quad;
    q.x0 -= margin;
    q.x1 += margin;
    q.y1 += margin;
    q.u0 -= margin * duPerWorld;
    q.u1 += margin * duPerWorld;
    q.v1 += margin * dvPerWorld;
    return q;
}

float getRingReach()
{
    return RING_RADIUS + RING_SOFTNESS;
}

NodeScope::NodeScope(const GameWorldBase& world, const MapPoint pt)
    : prevWorld_(current().world), prevPt_(current().pt), prevIsKnown_(current().isKnown),
      prevStrength_(current().strength)
{
    Current& c = current();
    c.world = &world;
    c.pt = pt;
    c.isKnown = false;
}

NodeScope::~NodeScope()
{
    Current& c = current();
    c.world = prevWorld_;
    c.pt = prevPt_;
    c.isKnown = prevIsKnown_;
    c.strength = prevStrength_;
}

namespace {
    float currentStrength()
    {
        Current& c = current();
        if(!c.isKnown)
        {
            RTTR_Assert(c.world != nullptr);
            c.strength = isOn() ? getSmoothStrength(*c.world, c.pt) : 0.f;
            c.isKnown = true;
        }
        return c.strength;
    }
} // namespace

bool isInLava()
{
    return isOn() && currentStrength() > 0.f;
}

bool draw(const unsigned texture, const GLsizei numVertices, const frame::SpriteArrays& arrays, const GLfloat minAlpha)
{
    // (natural objects have no layer of the player color: their sprite is one quad)
    if(numVertices != 4)
        return false;
    const Quad body = getQuad(arrays);
    if(!(body.x1 > body.x0 && body.y1 > body.y0))
        return false;
    Gl& g = gl();
    if(!ensureProgram(g))
        return false;
    const Quad q = extend(body, getRingReach());
    const std::array<GLfloat, 8> vertices = {q.x0, q.y0, q.x0, q.y1, q.x1, q.y1, q.x1, q.y0};
    const std::array<GLfloat, 8> texCoords = {q.u0, q.v0, q.u0, q.v1, q.u1, q.v1, q.u1, q.v0};
    glUseProgram(g.program.get());
    glUniform4f(g.uvRect, body.u0, body.v0, body.u1, body.v1);
    glUniform2f(g.uvPerWorld, (body.u1 - body.u0) / (body.x1 - body.x0), (body.v1 - body.v0) / (body.y1 - body.y0));
    glUniform1f(g.minAlpha, minAlpha);
    glUniform1f(g.strength, currentStrength());
    glUniform1f(g.ringStrength, getRingShare());
    glUniform2f(g.node, static_cast<GLfloat>(current().pt.x), static_cast<GLfloat>(current().pt.y));
    VIDEODRIVER.bindTexture(texture);
    glColor4ubv(arrays.colors ? arrays.colors : arrays.color.data());
    glVertexPointer(2, GL_FLOAT, 0, vertices.data());
    glTexCoordPointer(2, GL_FLOAT, 0, texCoords.data());
    glDrawArrays(GL_QUADS, 0, 4);
    glUseProgram(0);
    return true;
}

} // namespace graphicsMod::lavaFoot
