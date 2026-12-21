// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/SpriteBatch.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/StreamArrays.h"
#include <algorithm>
#include <cstddef>
#include <cstring>

namespace graphicsMod::spriteBatch {

void Batch::clear()
{
    vertices_.clear();
    draws_.clear();
    hasColor_ = false;
}

void Batch::add(unsigned texture, GLsizei numVertices, const frame::SpriteArrays& arrays, GLfloat minAlpha, Blend blend)
{
    const auto first = static_cast<GLint>(vertices_.size());
    for(GLsizei i = 0; i < numVertices; i++)
    {
        Vertex v;
        v.x = arrays.vertices[i * 2];
        v.y = arrays.vertices[i * 2 + 1];
        v.u = arrays.texCoords[i * 2];
        v.v = arrays.texCoords[i * 2 + 1];
        std::memcpy(v.color, arrays.colors ? arrays.colors + i * 4 : arrays.color.data(), 4);
        vertices_.push_back(v);
    }
    if(!arrays.colors && blend == Blend::Normal)
    {
        std::copy(arrays.color.begin(), arrays.color.end(), color_);
        hasColor_ = true;
    }
    draws_.push_back(Draw{texture, minAlpha, first, numVertices, blend});
}

size_t Batch::runEnd(size_t begin) const
{
    size_t end = begin + 1;
    while(end < draws_.size() && draws_[end].texture == draws_[begin].texture
          && draws_[end].minAlpha == draws_[begin].minAlpha //-V550
          && draws_[end].blend == draws_[begin].blend)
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
    };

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

    void setBlend(Blend blend)
    {
        switch(blend)
        {
            case Blend::Normal: glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); break;
            // dst * src + src * dst: twice the texture times what is drawn, the alpha of the frame buffer kept
            case Blend::Shade: glBlendFuncSeparate(GL_DST_COLOR, GL_SRC_COLOR, GL_ZERO, GL_ONE); break;
            // dst + src * alpha, the alpha of the frame buffer kept
            case Blend::add: glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ZERO, GL_ONE); break;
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

void add(unsigned texture, GLsizei numVertices, const frame::SpriteArrays& arrays, GLfloat minAlpha, Blend blend)
{
    State& s = state();
    if(s.collecting && numVertices > 0)
        s.batch.add(texture, numVertices, arrays, minAlpha, blend);
}

bool canShade()
{
    return glBlendFuncSeparate != nullptr;
}

void flush()
{
    State& s = state();
    if(s.batch.empty())
        return;
    const std::vector<Vertex>& vertices = s.batch.getVertices();
    const std::vector<Draw>& draws = s.batch.getDraws();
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
    GLfloat minAlpha = 0.f;
    Blend blend = Blend::Normal;
    unsigned numDraws = 0;
    for(size_t begin = 0; begin < draws.size();)
    {
        const size_t end = s.batch.runEnd(begin);
        const Draw& d = draws[begin];
        VIDEODRIVER.bindTexture(d.texture);
        if(d.minAlpha != minAlpha) //-V550
        {
            glAlphaFunc(GL_GREATER, d.minAlpha);
            minAlpha = d.minAlpha;
        }
        if(d.blend != blend)
        {
            setBlend(d.blend);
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
    if(minAlpha != 0.f) //-V550
        glAlphaFunc(GL_GREATER, 0.f);
    if(blend != Blend::Normal)
        setBlend(Blend::Normal);
    glDisableClientState(GL_COLOR_ARRAY);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    if(s.batch.hasColor())
    {
        const GLubyte* c = s.batch.getColor();
        glColor4ub(c[0], c[1], c[2], c[3]);
    }
    s.stats.sprites += static_cast<unsigned>(draws.size());
    s.stats.draws += numDraws;
    s.stats.batches++;
    s.batch.clear();
}

Stats getStats()
{
    State& s = state();
    const Stats result = s.stats;
    s.stats = Stats{};
    return result;
}

} // namespace graphicsMod::spriteBatch
