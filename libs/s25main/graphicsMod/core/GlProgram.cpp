// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlProgram.h"
#include "Fallback.h"
#include <stdexcept>
#include <utility>

namespace graphicsMod::glProgram {

namespace {
    constexpr GLsizei LOG_SIZE = 4096;
} // namespace

gl::Shader compile(GLenum type, const char* source, const std::string& what)
{
    if(fallback::isForced(fallback::Step::Compile, what))
        throw std::runtime_error(what + ": forced failure (test)");
    gl::Shader shader;
    shader.create(type);
    glShaderSource(shader.get(), 1, &source, nullptr);
    glCompileShader(shader.get());
    GLint ok = 0;
    glGetShaderiv(shader.get(), GL_COMPILE_STATUS, &ok);
    if(!ok)
    {
        std::string log(LOG_SIZE, '\0');
        GLsizei len = 0;
        glGetShaderInfoLog(shader.get(), LOG_SIZE, &len, &log[0]);
        throw std::runtime_error(what + ": " + log.substr(0, static_cast<size_t>(len)));
    }
    return shader;
}

gl::Program link(gl::Shader vertexShader, gl::Shader fragmentShader, const std::string& what,
                 const BeforeLink& beforeLink)
{
    if(fallback::isForced(fallback::Step::Link, what))
        throw std::runtime_error(what + ": forced failure (test)");
    gl::Program program;
    program.create();
    glAttachShader(program.get(), vertexShader.get());
    glAttachShader(program.get(), fragmentShader.get());
    if(beforeLink)
        beforeLink(program.get());
    glLinkProgram(program.get());
    // (the program keeps what it needs of them)
    vertexShader.reset();
    fragmentShader.reset();
    GLint ok = 0;
    glGetProgramiv(program.get(), GL_LINK_STATUS, &ok);
    if(!ok)
    {
        std::string log(LOG_SIZE, '\0');
        GLsizei len = 0;
        glGetProgramInfoLog(program.get(), LOG_SIZE, &len, &log[0]);
        throw std::runtime_error(what + ": " + log.substr(0, static_cast<size_t>(len)));
    }
    return program;
}

gl::Program build(const char* vertexSource, const char* fragmentSource, const std::string& vertexWhat,
                  const std::string& fragmentWhat, const std::string& linkWhat, const BeforeLink& beforeLink)
{
    gl::Shader vs = compile(GL_VERTEX_SHADER, vertexSource, vertexWhat);
    gl::Shader fs = compile(GL_FRAGMENT_SHADER, fragmentSource, fragmentWhat);
    return link(std::move(vs), std::move(fs), linkWhat, beforeLink);
}

} // namespace graphicsMod::glProgram
