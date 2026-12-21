// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "GlHandle.h"
#include <glad/glad.h>
#include <functional>
#include <string>

namespace graphicsMod::glFramebuffer {
struct Functions;
}

/// Textures computed once on the GPU: a program drawn over the whole texture (a pattern that is fixed to the world
/// and read many times per frame afterwards). Game independent.
namespace graphicsMod::glBake {

/// Size and format of a baked texture; it is read with linear filtering and repeats
struct Target
{
    unsigned width = 0, height = 0;
    GLint internalFormat = GL_RGBA8;
};

/// Draws program with a full screen quad (clip space -1..1 in gl_Vertex) into a new texture of the target (not empty)
/// and returns it, bound on the active texture unit. setUniforms runs with the program in use. The framebuffer,
/// viewport, program, blending and the other enables of the caller stay as they were. what names the texture in the
/// error: throws std::runtime_error if the framebuffer is incomplete.
gl::Texture render(const glFramebuffer::Functions& fb, GLuint program, const Target& target,
                   const std::function<void()>& setUniforms, const std::string& what);

} // namespace graphicsMod::glBake
