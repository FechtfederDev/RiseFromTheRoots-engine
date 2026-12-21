// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "GlContext.h"
#include "GlFramebuffer.h"
#include <glad/glad.h>
#include <cstddef>
#include <utility>
#include <vector>

/// Owners of the OpenGL objects of the graphics mod (RAII, as ogl::BufferHandle). An owner deletes its object when it
/// is reset, replaced or destroyed, but only while the GL context that created it is current (glContext::getId()): the
/// objects of a context that is gone are only forgotten. So a module releases its objects by resetting its owners, in
/// the release function of glContext::addReleaser, and owners in static storage do not touch GL during exit (the
/// context is reported destroyed before). Game independent.
namespace graphicsMod::gl {

/// Kinds of objects: create() returns a new name (0 if GL could not create one), destroy() deletes one
struct BufferKind
{
    static GLuint create()
    {
        GLuint name = 0;
        glGenBuffers(1, &name);
        return name;
    }
    static void destroy(GLuint name) { glDeleteBuffers(1, &name); }
};
struct TextureKind
{
    static GLuint create()
    {
        GLuint name = 0;
        glGenTextures(1, &name);
        return name;
    }
    static void destroy(GLuint name) { glDeleteTextures(1, &name); }
};
struct ShaderKind
{
    /// type: GL_VERTEX_SHADER or GL_FRAGMENT_SHADER
    static GLuint create(GLenum type) { return glCreateShader(type); }
    static void destroy(GLuint name) { glDeleteShader(name); }
};
struct ProgramKind
{
    static GLuint create() { return glCreateProgram(); }
    static void destroy(GLuint name) { glDeleteProgram(name); }
};
/// The framebuffer functions are loaded per module (glFramebuffer::Functions): the owner keeps the delete function of
/// the functions it was created with
struct FramebufferKind
{
    void(APIENTRYP deleteFramebuffers)(GLsizei, const GLuint*) = nullptr;

    GLuint create(const glFramebuffer::Functions& functions)
    {
        deleteFramebuffers = functions.deleteFramebuffers;
        GLuint name = 0;
        functions.genFramebuffers(1, &name);
        return name;
    }
    void destroy(GLuint name) const { deleteFramebuffers(1, &name); }
};
struct RenderbufferKind
{
    void(APIENTRYP deleteRenderbuffers)(GLsizei, const GLuint*) = nullptr;

    GLuint create(const glFramebuffer::Functions& functions)
    {
        deleteRenderbuffers = functions.deleteRenderbuffers;
        GLuint name = 0;
        functions.genRenderbuffers(1, &name);
        return name;
    }
    void destroy(GLuint name) const { deleteRenderbuffers(1, &name); }
};

/// Owner of one object of the kind Kind. Not copyable; moving hands the object over.
template<class Kind>
class Handle : private Kind
{
public:
    Handle() = default;
    Handle(Handle&& other) noexcept : Kind(other), name_(other.name_), contextId_(other.contextId_) { other.name_ = 0; }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    Handle& operator=(Handle&& other) noexcept
    {
        if(this != &other)
        {
            reset();
            static_cast<Kind&>(*this) = other;
            name_ = std::exchange(other.name_, 0u);
            contextId_ = other.contextId_;
        }
        return *this;
    }
    ~Handle() { reset(); }

    /// Creates a new object in the current context (the one held before is deleted). args: those of Kind::create
    template<class... Args>
    void create(Args&&... args)
    {
        reset();
        name_ = Kind::create(std::forward<Args>(args)...);
        contextId_ = glContext::getId();
    }
    /// Deletes the object (only forgets it if its context is gone)
    void reset() noexcept
    {
        if(name_ && contextId_ == glContext::getId())
            Kind::destroy(name_);
        name_ = 0;
    }
    GLuint get() const { return name_; }
    bool isValid() const { return name_ != 0u; }

private:
    GLuint name_ = 0;
    unsigned contextId_ = 0;
};

using Buffer = Handle<BufferKind>;
using Texture = Handle<TextureKind>;
using Shader = Handle<ShaderKind>;
using Program = Handle<ProgramKind>;
using Framebuffer = Handle<FramebufferKind>;
using Renderbuffer = Handle<RenderbufferKind>;

/// Owner of a growing list of query objects, created in steps with one call each (asking the driver for new names may
/// wait for its thread) and deleted together
class Queries
{
public:
    Queries() = default;
    Queries(Queries&& other) noexcept : names_(std::move(other.names_)), contextId_(other.contextId_)
    {
        other.names_.clear();
    }
    Queries(const Queries&) = delete;
    Queries& operator=(const Queries&) = delete;
    Queries& operator=(Queries&& other) noexcept
    {
        if(this != &other)
        {
            reset();
            names_ = std::move(other.names_);
            other.names_.clear();
            contextId_ = other.contextId_;
        }
        return *this;
    }
    ~Queries() { reset(); }

    /// Appends count new queries in the current context (the list must be empty or from it)
    void grow(std::size_t count)
    {
        if(names_.empty())
            contextId_ = glContext::getId();
        const std::size_t first = names_.size();
        names_.resize(first + count);
        glGenQueries(static_cast<GLsizei>(count), &names_[first]);
    }
    /// Deletes all queries (only forgets them if their context is gone)
    void reset() noexcept
    {
        if(!names_.empty() && contextId_ == glContext::getId())
            glDeleteQueries(static_cast<GLsizei>(names_.size()), names_.data());
        names_.clear();
    }
    std::size_t size() const { return names_.size(); }
    GLuint operator[](std::size_t index) const { return names_[index]; }

private:
    std::vector<GLuint> names_;
    unsigned contextId_ = 0;
};

} // namespace graphicsMod::gl
