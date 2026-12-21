// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "GlHandle.h"
#include <glad/glad.h>
#include <functional>
#include <string>

/// Compiling and linking the shader programs of the graphics mod, with one way to fail: a std::runtime_error whose
/// text is "<what>: <info log of the driver>", nothing left behind. The feature catches it and reports it to the
/// fallback (graphicsMod::fallback). The test hook of the fallback (Step::Compile, Step::Link) makes a step fail
/// before it touches GL. Game independent.
namespace graphicsMod::glProgram {

/// Called with the program after the shaders are attached and before it is linked (e.g. glBindAttribLocation)
using BeforeLink = std::function<void(GLuint program)>;

/// Compiles one shader stage (type GL_VERTEX_SHADER or GL_FRAGMENT_SHADER). Throws "<what>: <log>" if it does not
/// compile.
gl::Shader compile(GLenum type, const char* source, const std::string& what);
/// Links both shaders into a new program and deletes the shaders (also when it fails). Throws "<what>: <log>" if it
/// does not link.
gl::Program link(gl::Shader vertexShader, gl::Shader fragmentShader, const std::string& what,
                 const BeforeLink& beforeLink = nullptr);
/// Compiles both stages and links them (compile, link), each step with its own text for the error
gl::Program build(const char* vertexSource, const char* fragmentSource, const std::string& vertexWhat,
                  const std::string& fragmentWhat, const std::string& linkWhat, const BeforeLink& beforeLink = nullptr);

} // namespace graphicsMod::glProgram
