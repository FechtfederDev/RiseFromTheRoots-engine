// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>

/// Vertex data built on the CPU for one draw (an array of structs, one per vertex) go into a buffer object first, in
/// one copy, instead of being drawn from client arrays. With client arrays a threaded GL driver (Mesa glthread) copies
/// the whole interleaved block once per attribute pointer (an overlay vertex of the terrain has nine), which made the
/// copy the largest single cost of the overlays when zoomed out (Steam Deck, zoom 0.5: 3.5 of 24.7 ms CPU).
/// Same vertices, same order, same image. Game independent.
///
/// Switch for measuring and as a fallback: STREAM_ARRAYS=0 of core/DevConfig draws from client arrays.
namespace graphicsMod::streamArrays {

/// The data of one draw. The constructor binds GL_ARRAY_BUFFER: the stream buffer holding a copy of the data, or 0
/// (client arrays: switched off). Set the pointers with at() while it is bound; the caller restores the binding.
class Upload
{
public:
    Upload(const void* data, std::size_t bytes);
    /// The pointer for gl*Pointer of a member of the vertices (an address inside data)
    const void* at(const void* member) const;

private:
    const char* data_;
    bool buffer_;
};

/// false: STREAM_ARRAYS=0 (client arrays)
bool isOn();

/// glBufferData and glBufferSubData with data, in pieces that a threaded driver (Mesa glthread) queues without waiting:
/// it waits for its thread before every command larger than 8 KiB (MARSHAL_MAX_CMD_SIZE) and, on radeonsi and
/// llvmpipe, takes no other way for glBufferSubData. bufferData gives the buffer new storage first.
void bufferData(unsigned target, std::size_t bytes, const void* data, unsigned usage);
void bufferSubData(unsigned target, std::size_t offset, std::size_t bytes, const void* data);

/// Most draws in one glMultiDrawArrays call made by multiDraw. A driver reserves the space of a call in its command
/// buffer from the number of draws; radeonsi on RDNA4 writes more per draw of a multi draw than it reserves (14 instead
/// of 10 dwords), so a call of several hundred draws can overflow the command buffer.
constexpr int MAX_MULTI_DRAWS = 128;
/// The runs (first vertex, number of vertices) of the bound arrays drawn as glMultiDrawArrays in calls of at most
/// MAX_MULTI_DRAWS draws, one glDrawArrays per run without it. Draws the same as one glDrawArrays per run.
void multiDraw(unsigned mode, const int* firsts, const int* counts, int drawCount);

} // namespace graphicsMod::streamArrays
