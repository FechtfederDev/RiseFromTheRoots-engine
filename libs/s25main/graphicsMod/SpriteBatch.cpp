// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/SpriteBatch.h"
#include "RTTR_Assert.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/core/StreamArrays.h"
#include "s25util/Log.h"
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <stdexcept>

namespace graphicsMod::spriteBatch {

void appendVertices(std::vector<Vertex>& vertices, GLsizei numVertices, const frame::SpriteArrays& arrays)
{
    for(GLsizei i = 0; i < numVertices; i++)
    {
        Vertex v;
        v.x = arrays.vertices[i * 2];
        v.y = arrays.vertices[i * 2 + 1];
        v.u = arrays.texCoords[i * 2];
        v.v = arrays.texCoords[i * 2 + 1];
        std::memcpy(v.color, arrays.colors ? arrays.colors + i * 4 : arrays.color.data(), 4);
        vertices.push_back(v);
    }
}

void Batch::clear()
{
    vertices_.clear();
    draws_.clear();
    hasColor_ = false;
}

namespace {
    /// Color of a vertex with a soft edge: the sum with the light, scaled so that SOFT_EDGE_WHITE is white
    GLubyte toSoftEdgeColor(const GLubyte color, const GLubyte light)
    {
        constexpr unsigned maxColor = 255;
        return static_cast<GLubyte>(((color + light) * SOFT_EDGE_WHITE + (maxColor / 2)) / maxColor);
    }
} // namespace

void Batch::addSoftEdge(unsigned texture, GLsizei numVertices, const frame::SpriteArrays& arrays,
                        const GLubyte* lightColors, GLfloat minAlpha)
{
    constexpr unsigned numColors = 3;
    const size_t first = vertices_.size();
    add(texture, numVertices, arrays, minAlpha);
    draws_.back().softEdge = true;
    for(size_t i = first; i < vertices_.size(); i++)
    {
        const GLubyte* const light = lightColors ? lightColors + ((i - first) * 4) : nullptr;
        for(unsigned c = 0; c < numColors; c++)
            vertices_[i].color[c] = toSoftEdgeColor(vertices_[i].color[c], light ? light[c] : GLubyte(0));
    }
}

void Batch::add(unsigned texture, GLsizei numVertices, const frame::SpriteArrays& arrays, GLfloat minAlpha, Blend blend)
{
    const auto first = static_cast<GLint>(vertices_.size());
    appendVertices(vertices_, numVertices, arrays);
    if(!arrays.colors && blend == Blend::Normal)
    {
        std::copy(arrays.color.begin(), arrays.color.end(), color_);
        hasColor_ = true;
    }
    draws_.push_back(Draw{texture, minAlpha, first, numVertices, blend, false});
}

void Batch::addErasing(const Batch& batch, const Draw& draw, const GLfloat minAlpha)
{
    RTTR_Assert(&batch != this);
    RTTR_Assert(draw.first >= 0 && draw.first + draw.count <= static_cast<GLint>(batch.vertices_.size()));
    const auto first = static_cast<GLint>(vertices_.size());
    const auto from = batch.vertices_.begin() + draw.first;
    vertices_.insert(vertices_.end(), from, from + draw.count);
    draws_.push_back(Draw{draw.texture, minAlpha, first, draw.count, Blend::Erase, draw.softEdge});
}

size_t Batch::runEnd(size_t begin) const
{
    size_t end = begin + 1;
    while(end < draws_.size() && draws_[end].texture == draws_[begin].texture
          && draws_[end].minAlpha == draws_[begin].minAlpha //-V550
          && draws_[end].blend == draws_[begin].blend && draws_[end].softEdge == draws_[begin].softEdge)
        end++;
    return end;
}

namespace {
    struct State
    {
        /// GL functions tried and missing; buffer of this context
        bool tried = false;
        bool failed = false;
        gl::Buffer buffer;
        bool collecting = false;
        Batch batch;
        std::vector<GLint> firsts;
        std::vector<GLsizei> counts;
        Stats stats;
        /// Program of the soft edge (bindSoftEdge), built once per context
        bool softEdgeTried = false;
        gl::Program softEdge;
        GLint softEdgeMinAlpha = -1;
    };

    const graphicsMod::glsl::Source SOFT_EDGE_VERTEX_SHADER("sprites/SoftEdge.vert.glsl");
    const graphicsMod::glsl::Source SOFT_EDGE_SHADER("sprites/SoftEdge.frag.glsl");
    /// Name of the soft edge in the fallback report
    constexpr char SOFT_EDGE_NAME[] = "sprite soft edge";

    void release(bool /*contextCurrent*/);

    State& state()
    {
        static State s;
        static const bool registered = (glContext::addReleaser(release), true);
        (void)registered;
        return s;
    }

    void release(bool /*contextCurrent*/)
    {
        State& s = state();
        s.buffer.reset();
        s.tried = s.failed = false;
        s.collecting = false;
        s.batch.clear();
        s.softEdge.reset();
        s.softEdgeTried = false;
        s.softEdgeMinAlpha = -1;
    }

    bool ensureSoftEdge(State& s)
    {
        if(s.softEdgeTried)
            return s.softEdge.isValid();
        s.softEdgeTried = true;
        try
        {
            s.softEdge = glProgram::build(SOFT_EDGE_VERTEX_SHADER, SOFT_EDGE_SHADER, "soft edge shader (vertex)",
                                          "soft edge shader (fragment)", "soft edge shader (link)");
            glUseProgram(s.softEdge.get());
            glUniform1i(glGetUniformLocation(s.softEdge.get(), "uTex"), 0);
            glUniform1f(glGetUniformLocation(s.softEdge.get(), "uColorScale"), 255.f / SOFT_EDGE_WHITE);
            s.softEdgeMinAlpha = glGetUniformLocation(s.softEdge.get(), "uMinAlpha");
            glUseProgram(0);
        } catch(const std::exception& e)
        {
            glUseProgram(0);
            s.softEdge.reset();
            fallback::fail(SOFT_EDGE_NAME, e.what());
            LOG.write("Soft edges of sprites are not available, they draw with the alpha test: %1%\n") % e.what();
        }
        return s.softEdge.isValid();
    }

    bool isAvailable(State& s)
    {
        if(!s.tried)
        {
            s.tried = true;
            s.failed = !glGenBuffers || !glBindBuffer || !glBufferData || !glBufferSubData || !glDeleteBuffers
                       || !glMultiDrawArrays;
        }
        return !s.failed;
    }

    const GLvoid* offset(size_t bytes) { return reinterpret_cast<const GLvoid*>(bytes); }

    void setBlend(Blend blend, Target target)
    {
        switch(blend)
        {
            case Blend::Normal:
                if(target == Target::Image)
                    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                else
                    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
                break;
            // dst * src + src * dst: twice the texture times what is drawn, the alpha of the frame buffer kept
            case Blend::Shade: glBlendFuncSeparate(GL_DST_COLOR, GL_SRC_COLOR, GL_ZERO, GL_ONE); break;
            // dst + src * alpha, the alpha of the frame buffer kept
            case Blend::add: glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ZERO, GL_ONE); break;
            case Blend::Erase: glBlendFunc(GL_ZERO, GL_ONE_MINUS_SRC_ALPHA); break;
        }
    }
} // namespace

void begin()
{
    State& s = state();
    s.batch.clear();
    s.collecting = isAvailable(s);
}

void end()
{
    State& s = state();
    if(!s.collecting)
        return;
    flush();
    s.collecting = false;
}

bool isCollecting()
{
    return state().collecting;
}

const Batch& getCollected()
{
    return state().batch;
}

void add(unsigned texture, GLsizei numVertices, const frame::SpriteArrays& arrays, GLfloat minAlpha, Blend blend)
{
    State& s = state();
    if(s.collecting && numVertices > 0)
        s.batch.add(texture, numVertices, arrays, minAlpha, blend);
}

bool hasSoftEdge()
{
    return ensureSoftEdge(state());
}

void addSoftEdge(unsigned texture, GLsizei numVertices, const frame::SpriteArrays& arrays, const GLubyte* lightColors,
                 GLfloat minAlpha)
{
    State& s = state();
    if(s.collecting && numVertices > 0)
        s.batch.addSoftEdge(texture, numVertices, arrays, lightColors, minAlpha);
}

bool bindSoftEdge(GLfloat minAlpha)
{
    State& s = state();
    if(!ensureSoftEdge(s))
        return false;
    glUseProgram(s.softEdge.get());
    glUniform1f(s.softEdgeMinAlpha, minAlpha);
    return true;
}

void unbindSoftEdge()
{
    glUseProgram(0);
}

bool canShade()
{
    return glBlendFuncSeparate != nullptr;
}

bool canDrawLayer()
{
    return canShade();
}

void flush()
{
    State& s = state();
    if(s.batch.empty())
        return;
    draw(s.batch, Target::Image);
    s.batch.clear();
}

void draw(const Batch& batch, const Target target)
{
    if(batch.empty())
        return;
    State& s = state();
    const std::vector<Vertex>& vertices = batch.getVertices();
    const std::vector<Draw>& draws = batch.getDraws();
    if(!s.buffer.isValid())
        s.buffer.create();
    glBindBuffer(GL_ARRAY_BUFFER, s.buffer.get());
    // (in pieces: one command of a whole image would make a threaded driver wait for its thread)
    streamArrays::bufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STREAM_DRAW);
    // As the sprite classes set up their arrays (vertex and texture coordinate arrays are on in the world)
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(2, GL_FLOAT, sizeof(Vertex), offset(offsetof(Vertex, x)));
    glTexCoordPointer(2, GL_FLOAT, sizeof(Vertex), offset(offsetof(Vertex, u)));
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(Vertex), offset(offsetof(Vertex, color)));
    GLfloat minAlpha = 0.f, softMinAlpha = 0.f;
    Blend blend = Blend::Normal;
    if(target == Target::Layer)
        setBlend(blend, target);
    bool soft = false;
    unsigned numDraws = 0;
    for(size_t begin = 0; begin < draws.size();)
    {
        const size_t end = batch.runEnd(begin);
        const Draw& d = draws[begin];
        if(d.blend == Blend::Erase && target == Target::Image)
        {
            begin = end;
            continue;
        }
        VIDEODRIVER.bindTexture(d.texture);
        // (the soft edge does the alpha test in its program)
        if(d.softEdge && (!soft || d.minAlpha != softMinAlpha)) //-V550
        {
            bindSoftEdge(d.minAlpha);
            softMinAlpha = d.minAlpha;
        } else if(soft && !d.softEdge)
            unbindSoftEdge();
        soft = d.softEdge;
        if(const GLfloat test = soft ? 0.f : d.minAlpha; test != minAlpha) //-V550
        {
            glAlphaFunc(GL_GREATER, test);
            minAlpha = test;
        }
        if(d.blend != blend)
        {
            setBlend(d.blend, target);
            blend = d.blend;
        }
        if(end - begin == 1)
            glDrawArrays(GL_QUADS, d.first, d.count);
        else
        {
            s.firsts.clear();
            s.counts.clear();
            for(size_t i = begin; i < end; i++)
            {
                s.firsts.push_back(draws[i].first);
                s.counts.push_back(draws[i].count);
            }
            streamArrays::multiDraw(GL_QUADS, s.firsts.data(), s.counts.data(), static_cast<int>(end - begin));
        }
        numDraws++;
        begin = end;
    }
    if(soft)
        unbindSoftEdge();
    if(minAlpha != 0.f) //-V550
        glAlphaFunc(GL_GREATER, 0.f);
    if(blend != Blend::Normal || target == Target::Layer)
        setBlend(Blend::Normal, Target::Image);
    glDisableClientState(GL_COLOR_ARRAY);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    if(batch.hasColor())
    {
        const GLubyte* c = batch.getColor();
        glColor4ub(c[0], c[1], c[2], c[3]);
    }
    s.stats.sprites += static_cast<unsigned>(draws.size());
    s.stats.draws += numDraws;
    s.stats.batches++;
}

Stats getStats()
{
    State& s = state();
    const Stats result = s.stats;
    s.stats = Stats{};
    return result;
}

} // namespace graphicsMod::spriteBatch
