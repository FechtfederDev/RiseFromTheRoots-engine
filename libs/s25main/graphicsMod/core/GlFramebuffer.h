// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <glad/glad.h>
#include <functional>
#include <string>

namespace graphicsMod {

/// OpenGL functions not in the OpenGL 2.0 core, loaded by name
using GlProcLoader = std::function<void*(const std::string&)>;

/// Framebuffer objects (OpenGL 3.0 / ARB_framebuffer_object, EXT_framebuffer_object as fallback). glad is generated
/// for OpenGL 2.0 without them, so the functions are loaded by name. Used by the world look (PostChain) and the
/// capture mode (offscreen world). The pointers belong to the context they were loaded in.
namespace glFramebuffer {
    constexpr GLenum FRAMEBUFFER = 0x8D40;
    constexpr GLenum RENDERBUFFER = 0x8D41;
    constexpr GLenum COLOR_ATTACHMENT0 = 0x8CE0;
    constexpr GLenum FRAMEBUFFER_COMPLETE = 0x8CD5;
    constexpr GLenum FRAMEBUFFER_BINDING = 0x8CA6;
    constexpr GLenum DEPTH_ATTACHMENT = 0x8D00;

    struct Functions
    {
        void(APIENTRYP genFramebuffers)(GLsizei, GLuint*) = nullptr;
        void(APIENTRYP deleteFramebuffers)(GLsizei, const GLuint*) = nullptr;
        void(APIENTRYP bindFramebuffer)(GLenum, GLuint) = nullptr;
        GLenum(APIENTRYP checkFramebufferStatus)(GLenum) = nullptr;
        void(APIENTRYP framebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint) = nullptr;
        void(APIENTRYP framebufferRenderbuffer)(GLenum, GLenum, GLenum, GLuint) = nullptr;
        void(APIENTRYP genRenderbuffers)(GLsizei, GLuint*) = nullptr;
        void(APIENTRYP deleteRenderbuffers)(GLsizei, const GLuint*) = nullptr;
        void(APIENTRYP bindRenderbuffer)(GLenum, GLuint) = nullptr;
        void(APIENTRYP renderbufferStorage)(GLenum, GLenum, GLsizei, GLsizei) = nullptr;

        /// Load all functions with the loader (the core name, else with the suffix EXT). False if one is missing or
        /// there is no loader: then none may be used.
        bool load(const GlProcLoader& loader);
        /// The framebuffer bound to FRAMEBUFFER is complete. what names it for the test hook of the fallback
        /// (fallback::Step::Framebuffer), which makes it incomplete without asking GL.
        bool isComplete(const std::string& what) const;
    };

} // namespace glFramebuffer
} // namespace graphicsMod
