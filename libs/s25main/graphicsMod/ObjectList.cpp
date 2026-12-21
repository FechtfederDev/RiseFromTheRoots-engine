// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/ObjectList.h"
#include "RTTR_Assert.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/StreamArrays.h"
#include <cstddef>
#include <cstdint>
#include <limits>

namespace graphicsMod::objectList {
namespace {
    constexpr size_t NOT_LISTED = std::numeric_limits<size_t>::max();

    /// A scope open while recording. It goes into the list only when something is drawn in it: index NOT_LISTED until
    /// then.
    struct Open
    {
        Entry entry;
        size_t index;
        /// Size of the vertex data when it was opened
        size_t data;
        bool redraw;
    };

    struct State
    {
        bool requested = false;
        bool recording = false;
        /// Recorded completely (endImage) and usable
        bool complete = false;
        Key key;
        std::vector<Entry> entries;
        std::vector<GLfloat> data;
        std::vector<Open> open;
        /// Number of open scopes drawn again: what they draw is not recorded
        unsigned redraws = 0;
        /// Number of open Unrecorded scopes
        unsigned unrecorded = 0;
        /// Buffer object with the vertex data of the list (none yet: invalid), holding the list recorded last if
        /// uploaded
        gl::Buffer buffer;
        bool uploaded = false;
        /// The vertex data are bound from the buffer object (else from client arrays)
        bool bound = false;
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
        s.buffer.reset();
        s.uploaded = false;
        s.bound = false;
    }

    void stop(State& s)
    {
        s.recording = false;
        s.complete = false;
        s.uploaded = false;
        s.entries.clear();
        s.data.clear();
        s.open.clear();
        s.redraws = 0;
    }

    /// Something is drawn: the open scopes not yet in the list go into it, outermost first
    void listOpen(State& s)
    {
        for(Open& o : s.open)
        {
            if(o.index == NOT_LISTED)
            {
                o.index = s.entries.size();
                s.entries.push_back(o.entry);
            }
        }
    }

    /// The innermost open scope is drawn again: the listed scopes around it hold a redraw
    void markRedrawInOpen(State& s)
    {
        RTTR_Assert(!s.open.empty());
        for(auto it = s.open.begin(); it + 1 != s.open.end(); ++it)
        {
            if(it->index != NOT_LISTED)
                s.entries[it->index].holdsRedraw = true;
        }
    }
} // namespace

void request()
{
    state().requested = true;
}

void beginImage(const Key& key)
{
    State& s = state();
    stop(s);
    if(!s.requested)
        return;
    s.requested = false;
    s.recording = true;
    s.key = key;
}

void endImage()
{
    State& s = state();
    if(!s.recording)
        return;
    s.recording = false;
    s.complete = s.open.empty();
    s.open.clear();
    s.redraws = 0;
}

bool isRecording()
{
    const State& s = state();
    return s.recording && !s.redraws && !s.unrecorded;
}

bool isUsable(const Key& key)
{
    const State& s = state();
    return s.complete && s.key == key;
}

const std::vector<Entry>& entries()
{
    return state().entries;
}

const GLfloat* data(const Entry& sprite)
{
    const State& s = state();
    // (vertices and texture coordinates, 2 floats each per vertex)
    RTTR_Assert(sprite.kind == Kind::Sprite);
    RTTR_Assert(sprite.data + static_cast<size_t>(sprite.numVertices) * 4u <= s.data.size());
    return s.data.data() + sprite.data;
}

void bindData()
{
    State& s = state();
    s.bound = false;
    if(!glGenBuffers || !glBufferData || s.data.empty())
        return;
    if(!s.buffer.isValid())
        s.buffer.create();
    glBindBuffer(GL_ARRAY_BUFFER, s.buffer.get());
    if(!s.uploaded)
    {
        streamArrays::bufferData(GL_ARRAY_BUFFER, s.data.size() * sizeof(GLfloat), s.data.data(), GL_STREAM_DRAW);
        s.uploaded = true;
    }
    s.bound = true;
}

void unbindData()
{
    State& s = state();
    if(s.bound)
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    s.bound = false;
}

const GLfloat* glData(const Entry& sprite)
{
    const State& s = state();
    if(!s.bound)
        return data(sprite);
    return reinterpret_cast<const GLfloat*>(static_cast<uintptr_t>(sprite.data) * sizeof(GLfloat));
}

void addSprite(const frame::SpriteTexture& texture, GLsizei numVertices, unsigned playerColor, bool shadow,
               const frame::SpriteArrays* arrays)
{
    if(!isRecording())
        return;
    State& s = state();
    if(!arrays || !arrays->vertices || !arrays->texCoords || numVertices <= 0)
    {
        stop(s);
        return;
    }
    listOpen(s);
    Entry e;
    e.kind = Kind::Sprite;
    e.texture = texture.texture;
    e.hd = texture.hd;
    e.shadow = shadow;
    e.layer = captureMask::getLayer();
    e.numVertices = numVertices;
    e.playerColor = playerColor;
    e.light = texture.light;
    e.lightScale = texture.lightScale;
    e.height = texture.height;
    e.ground = texture.ground;
    e.geometryScale = texture.geometryScale;
    e.data = static_cast<uint32_t>(s.data.size());
    const auto n = static_cast<size_t>(numVertices) * 2u;
    s.data.insert(s.data.end(), arrays->vertices, arrays->vertices + n);
    s.data.insert(s.data.end(), arrays->texCoords, arrays->texCoords + n);
    s.entries.push_back(e);
}

void addOtherDraw()
{
    State& s = state();
    if(!s.recording || s.redraws)
        return;
    // The innermost scope with an object of its own is drawn again; a boundary stone has none (GameWorldView draws it)
    if(s.open.empty() || s.open.back().entry.kind == Kind::Stone)
    {
        stop(s);
        return;
    }
    listOpen(s);
    Open& o = s.open.back();
    s.entries.resize(o.index + 1);
    s.data.resize(o.data);
    s.entries.back().kind = Kind::Redraw;
    o.redraw = true;
    s.redraws++;
    markRedrawInOpen(s);
}

Scope::Scope(Kind kind, const GameWorldBase* world, noBase* object, const FOWObject* fow, MapPoint pt,
             const DrawPoint& pos, float altitude, bool redraw)
    : open_(isRecording())
{
    if(!open_)
        return;
    State& s = state();
    Entry e;
    e.kind = redraw ? Kind::Redraw : kind;
    e.scope = kind;
    e.world = world;
    e.object = object;
    e.fow = fow;
    e.pt = pt;
    e.pos = pos;
    e.altitude = altitude;
    s.open.push_back(Open{e, NOT_LISTED, s.data.size(), redraw});
    if(redraw)
    {
        // (drawn again: in the list whatever it draws)
        listOpen(s);
        s.redraws++;
        markRedrawInOpen(s);
    }
}

Scope::~Scope()
{
    if(!open_)
        return;
    State& s = state();
    // (stopped in between: nothing open any more)
    if(!s.recording || s.open.empty())
        return;
    const bool redraw = s.open.back().redraw;
    const bool listed = s.open.back().index != NOT_LISTED;
    s.open.pop_back();
    if(redraw)
        s.redraws--;
    else if(listed)
    {
        Entry e;
        e.kind = Kind::End;
        s.entries.push_back(e);
    }
}

Unrecorded::Unrecorded()
{
    state().unrecorded++;
}

Unrecorded::~Unrecorded()
{
    RTTR_Assert(state().unrecorded > 0);
    state().unrecorded--;
}

} // namespace graphicsMod::objectList
