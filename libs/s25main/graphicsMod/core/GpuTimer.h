// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

/// GPU times (timer queries) read without waiting for the driver. glGetQueryObjectuiv waits until a threaded driver
/// (Mesa glthread) has run every command before it, in every frame that reads a time. With OpenGL 4.5 the GPU writes
/// each result into a buffer that stays mapped (query buffer object, persistent mapping) and the CPU only looks at the
/// memory. Without OpenGL 4.5 (glGetQueryBufferObjectuiv, glBufferStorage) there are no GPU times: begin gives NONE,
/// nothing waits. Game independent.
namespace graphicsMod::gpuTimer {

constexpr unsigned NONE = ~0u;

/// Timer queries exist (OpenGL 3.3 or ARB/EXT_timer_query)
bool isAvailable();
/// The results come without waiting for the driver thread
bool isBuffered();
/// Starts a measurement (glBeginQuery GL_TIME_ELAPSED; only one at a time): its slot, NONE without isBuffered
unsigned begin();
/// Ends the measurement of the slot
void end(unsigned slot);
/// true once the GPU has the time of the slot (ms then); never waits for the GPU
bool poll(unsigned slot, double& ms);
/// The slot may be used again (after poll gave its time, or when its time is not needed any more)
void release(unsigned slot);

} // namespace graphicsMod::gpuTimer
