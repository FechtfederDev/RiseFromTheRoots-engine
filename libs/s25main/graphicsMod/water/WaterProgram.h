// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/core/GlHandle.h"

/// Inside the family water (graphicsMod/water): helpers of the core for its parts. Not for RttR.
namespace graphicsMod::waterSurface {
/// Compiles and links a program from GLSL 1.20 sources. Throws std::runtime_error with the log of the driver if it
/// fails or the driver lacks shaders (OpenGL 2.0).
gl::Program linkProgram(const char* vertexSource, const char* fragmentSource);
} // namespace graphicsMod::waterSurface
