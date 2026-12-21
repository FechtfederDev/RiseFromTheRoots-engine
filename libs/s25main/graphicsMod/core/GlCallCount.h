// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>

/// Diagnosis of the frame profiler (PROFILE_GLCOUNT of core/DevConfig): counts the GL calls of the game per profiler
/// section.
/// The glad pointers of the counted functions are replaced by wrappers that count (and with `time` measure the CPU
/// time inside the call) and then call the driver. Without install() nothing changes.
namespace graphicsMod::glCallCount {

enum Category
{
    Draw,            ///< glDrawArrays, glDrawElements, glMultiDrawArrays, glBegin
    Vertices,        ///< vertices of these draws
    Texture,         ///< glBindTexture, glActiveTexture
    Program,         ///< glUseProgram
    Uniform,         ///< glUniform*
    UniformLocation, ///< glGetUniformLocation
    Query,           ///< glGet*, glIsEnabled, glReadPixels, glGetTexImage, glFinish (may wait for the driver)
    State,           ///< glEnable/Disable, blend, texture environment and parameters, colour, scissor, attributes
    Matrix,          ///< matrix stack
    Arrays,          ///< client arrays, buffers bound, vertex attributes
    Upload,          ///< glTexImage2D, glTexSubImage2D, glBufferData, glBufferSubData, glCopyTexSubImage2D
    UploadKiB,       ///< KiB of these uploads (textures as 4 bytes per pixel)
    Immediate,       ///< glVertex*, glTexCoord*, glMultiTexCoord* between glBegin and glEnd
    Clear,           ///< glClear
    Calls,           ///< all counted calls
    TimeMs,          ///< CPU time inside the counted calls (only with `time`)
    NumCategories
};

using Counts = std::array<double, NumCategories>;

/// Replaces the glad pointers by the wrappers (once, after GL is loaded)
void install(bool time);
/// The following calls are counted into `target` (nullptr: not counted)
void setTarget(Counts* target);
const char* getName(Category category);

} // namespace graphicsMod::glCallCount
