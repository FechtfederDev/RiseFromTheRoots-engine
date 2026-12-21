// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlBake.h"
#include "Fallback.h"
#include "GlFramebuffer.h"

namespace graphicsMod::glBake {

gl::Texture render(const glFramebuffer::Functions& fb, GLuint program, const Target& target,
                   const std::function<void()>& setUniforms, const std::string& what)
{
    const auto width = static_cast<GLsizei>(target.width), height = static_cast<GLsizei>(target.height);
    GLint prevProgram = 0, prevFbo = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &prevProgram);
    glGetIntegerv(glFramebuffer::FRAMEBUFFER_BINDING, &prevFbo);
    gl::Texture texture;
    texture.create();
    glBindTexture(GL_TEXTURE_2D, texture.get());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexImage2D(GL_TEXTURE_2D, 0, target.internalFormat, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    gl::Framebuffer fbo;
    fbo.create(fb);
    fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, fbo.get());
    fb.framebufferTexture2D(glFramebuffer::FRAMEBUFFER, glFramebuffer::COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture.get(),
                            0);
    const bool isComplete = fb.isComplete(what);
    if(isComplete)
    {
        glPushAttrib(GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT | GL_VIEWPORT_BIT);
        glDisable(GL_BLEND);
        glDisable(GL_ALPHA_TEST);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_STENCIL_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glViewport(0, 0, width, height);
        glUseProgram(program);
        setUniforms();
        glBegin(GL_QUADS);
        glVertex2f(-1.f, -1.f);
        glVertex2f(1.f, -1.f);
        glVertex2f(1.f, 1.f);
        glVertex2f(-1.f, 1.f);
        glEnd();
        glPopAttrib();
    }
    fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, static_cast<GLuint>(prevFbo));
    glUseProgram(static_cast<GLuint>(prevProgram));
    fallback::require(isComplete, what + ": framebuffer incomplete");
    return texture;
}

} // namespace graphicsMod::glBake
