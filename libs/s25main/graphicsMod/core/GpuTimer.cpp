// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GpuTimer.h"
#include "GlContext.h"
#include "GlHandle.h"
#include <glad/glad.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace graphicsMod::gpuTimer {

namespace {
    constexpr GLenum TIME_ELAPSED = 0x88BF;
    constexpr GLenum COPY_WRITE_BUFFER = 0x8F37;
    constexpr GLbitfield MAP_READ_BIT = 0x0001;
    constexpr GLbitfield MAP_WRITE_BIT = 0x0002;
    constexpr GLbitfield MAP_PERSISTENT_BIT = 0x0040;
    constexpr GLbitfield MAP_COHERENT_BIT = 0x0080;
    /// Slots in the result buffer (4 bytes each); queries are created in steps of SLOT_STEP
    constexpr unsigned MAX_SLOTS = 65536;
    constexpr unsigned SLOT_STEP = 256;
    /// A slot whose result the GPU has not written yet (a time of 4.3 s)
    constexpr uint32_t PENDING = 0xFFFFFFFFu;

    using BufferStorage = void(APIENTRY*)(GLenum, GLsizeiptr, const void*, GLbitfield);
    using MapBufferRange = void*(APIENTRY*)(GLenum, GLintptr, GLsizeiptr, GLbitfield);
    using GetQueryBufferObjectuiv = void(APIENTRY*)(GLuint, GLuint, GLenum, GLintptr);

    struct State
    {
        unsigned context = 0; ///< glContext id the objects belong to
        bool available = false, buffered = false;
        GetQueryBufferObjectuiv getQueryBuffer = nullptr;
        gl::Buffer buffer;
        volatile uint32_t* results = nullptr;
        gl::Queries queries; ///< per slot
        std::vector<unsigned> free;
    };

    void releaseGl(bool /*contextCurrent*/);

    State& state()
    {
        static State s;
        static const bool registered = (glContext::addReleaser(releaseGl), true);
        (void)registered;
        return s;
    }

    void releaseGl(bool /*contextCurrent*/) { state() = State{}; }

    unsigned glVersion()
    {
        const auto* v = reinterpret_cast<const char*>(glGetString(GL_VERSION));
        unsigned major = 0, minor = 0;
        // The version string comes from the GL driver, the result is checked (two fields)
        // NOLINTNEXTLINE(bugprone-unchecked-string-to-number-conversion)
        if(!v || std::sscanf(v, "%u.%u", &major, &minor) != 2)
            return 0;
        return major * 10 + minor;
    }

    /// The state for the current context (set up on the first use in it)
    State& current()
    {
        State& s = state();
        const unsigned id = glContext::getId();
        if(s.context == id)
            return s;
        s = State{};
        s.context = id;
        if(!id || !glGenQueries || !glBeginQuery || !glGetQueryObjectuiv)
            return s;
        const unsigned version = glVersion();
        if(version >= 33)
            s.available = true;
        else
        {
            const auto* e = reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
            s.available = e && std::strstr(e, "timer_query");
        }
        const auto& loader = glContext::getProcLoader();
        if(!s.available || version < 45 || !loader || !glGenBuffers || !glBindBuffer)
            return s;
        const auto storage = reinterpret_cast<BufferStorage>(loader("glBufferStorage"));
        const auto map = reinterpret_cast<MapBufferRange>(loader("glMapBufferRange"));
        s.getQueryBuffer = reinterpret_cast<GetQueryBufferObjectuiv>(loader("glGetQueryBufferObjectuiv"));
        if(!storage || !map || !s.getQueryBuffer)
            return s;
        constexpr GLsizeiptr bytes = MAX_SLOTS * sizeof(uint32_t);
        const GLbitfield flags = MAP_READ_BIT | MAP_WRITE_BIT | MAP_PERSISTENT_BIT | MAP_COHERENT_BIT;
        s.buffer.create();
        glBindBuffer(COPY_WRITE_BUFFER, s.buffer.get());
        storage(COPY_WRITE_BUFFER, bytes, nullptr, flags);
        void* p = map(COPY_WRITE_BUFFER, 0, bytes, flags);
        glBindBuffer(COPY_WRITE_BUFFER, 0);
        if(!p)
        {
            s.buffer.reset();
            return s;
        }
        s.results = static_cast<volatile uint32_t*>(p);
        s.buffered = true;
        return s;
    }

    unsigned acquire(State& s)
    {
        if(s.free.empty())
        {
            const auto first = static_cast<unsigned>(s.queries.size());
            if(first >= MAX_SLOTS)
                return NONE;
            s.queries.grow(SLOT_STEP);
            for(unsigned i = first + SLOT_STEP; i-- > first;)
                s.free.push_back(i);
        }
        const unsigned slot = s.free.back();
        s.free.pop_back();
        return slot;
    }
} // namespace

bool isAvailable()
{
    return current().available;
}

bool isBuffered()
{
    return current().buffered;
}

unsigned begin()
{
    State& s = current();
    // (without the query buffer no times: asking the query would wait for the driver thread)
    if(!s.buffered)
        return NONE;
    const unsigned slot = acquire(s);
    if(slot == NONE)
        return NONE;
    if(s.buffered)
        s.results[slot] = PENDING;
    glBeginQuery(TIME_ELAPSED, s.queries[slot]);
    return slot;
}

void end(const unsigned slot)
{
    State& s = current();
    if(slot >= s.queries.size())
        return;
    glEndQuery(TIME_ELAPSED);
    if(s.buffered)
        s.getQueryBuffer(s.queries[slot], s.buffer.get(), GL_QUERY_RESULT,
                         static_cast<GLintptr>(slot * sizeof(uint32_t)));
}

bool poll(const unsigned slot, double& ms)
{
    State& s = current();
    if(slot >= s.queries.size())
        return false;
    if(!s.buffered)
        return false;
    const GLuint ns = s.results[slot];
    if(ns == PENDING)
        return false;
    ms = ns / 1e6;
    return true;
}

void release(const unsigned slot)
{
    State& s = current();
    if(slot >= s.queries.size())
        return;
    // A result the GPU has still to write would overwrite the next measurement of the slot: it is not used again
    if(s.results[slot] == PENDING)
        return;
    s.free.push_back(slot);
}

} // namespace graphicsMod::gpuTimer
