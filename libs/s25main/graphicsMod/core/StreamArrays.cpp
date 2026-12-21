// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "StreamArrays.h"
#include "DevConfig.h"
#include "GlContext.h"
#include "GlHandle.h"
#include <glad/glad.h>
#include <algorithm>

namespace graphicsMod::streamArrays {

namespace {
    struct State
    {
        gl::Buffer buffer;
    };
    void releaseGl(bool /*contextCurrent*/);
    State& state()
    {
        static State s;
        static const bool registered = (graphicsMod::glContext::addReleaser(releaseGl), true);
        (void)registered;
        return s;
    }
    void releaseGl(bool /*contextCurrent*/) { state().buffer.reset(); }
} // namespace

bool isOn()
{
    return devConfig::get().streamArrays;
}

Upload::Upload(const void* data, std::size_t bytes)
    : data_(static_cast<const char*>(data)), buffer_(isOn() && bytes > 0 && glGenBuffers && glBufferData)
{
    if(!buffer_)
    {
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        return;
    }
    State& s = state();
    if(!s.buffer.isValid())
        s.buffer.create();
    glBindBuffer(GL_ARRAY_BUFFER, s.buffer.get());
    // (new storage for every draw: the driver keeps the storage of the draws before until the GPU has read it)
    bufferData(GL_ARRAY_BUFFER, bytes, data, GL_STREAM_DRAW);
}

namespace {
    /// Data per command: below MARSHAL_MAX_CMD_SIZE (8 KiB - 8) with the command header
    constexpr std::size_t PIECE_BYTES = 8000;
} // namespace

void bufferData(const unsigned target, const std::size_t bytes, const void* data, const unsigned usage)
{
    if(bytes <= PIECE_BYTES || !data)
    {
        glBufferData(target, static_cast<GLsizeiptr>(bytes), data, usage);
        return;
    }
    glBufferData(target, static_cast<GLsizeiptr>(bytes), nullptr, usage);
    bufferSubData(target, 0, bytes, data);
}

void bufferSubData(const unsigned target, const std::size_t offset, const std::size_t bytes, const void* data)
{
    const auto* bytesIn = static_cast<const char*>(data);
    for(std::size_t done = 0; done < bytes; done += PIECE_BYTES)
    {
        const std::size_t n = std::min(PIECE_BYTES, bytes - done);
        glBufferSubData(target, static_cast<GLintptr>(offset + done), static_cast<GLsizeiptr>(n), bytesIn + done);
    }
}

const void* Upload::at(const void* member) const
{
    if(!buffer_)
        return member;
    return reinterpret_cast<const void*>(static_cast<std::size_t>(static_cast<const char*>(member) - data_));
}

void multiDraw(const unsigned mode, const int* firsts, const int* counts, const int drawCount)
{
    if(!glMultiDrawArrays)
    {
        for(int i = 0; i < drawCount; i++)
            glDrawArrays(mode, firsts[i], counts[i]);
        return;
    }
    for(int i = 0; i < drawCount; i += MAX_MULTI_DRAWS)
        glMultiDrawArrays(mode, firsts + i, counts + i, std::min(MAX_MULTI_DRAWS, drawCount - i));
}

} // namespace graphicsMod::streamArrays
