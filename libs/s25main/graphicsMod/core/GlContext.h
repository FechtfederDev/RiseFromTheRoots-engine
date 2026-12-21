// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <functional>
#include <string>

/// Life of the OpenGL context for the graphics mod. Its modules keep GL objects (shader programs, textures,
/// framebuffers, function pointers) that belong to one context. The video driver wrapper reports when a context is
/// created and when it is about to be destroyed; the modules release their objects then and create them again on the
/// next use, in the new context. Game independent.
namespace graphicsMod::glContext {

/// A GL context was created and made current. Objects still held from an earlier context that was not reported as
/// destroyed are dropped without deleting them (they are gone with it). loader: GL functions by name (for those
/// glad does not load, e.g. gpuTimer)
void created(std::function<void*(const std::string&)> loader = {});
/// The loader of the current context (empty without one)
const std::function<void*(const std::string&)>& getProcLoader();
/// The current GL context is about to be destroyed: every module deletes its GL objects while it is still current
void destroying();
/// Development (e.g. after the GLSL files were read again, glsl::reload): every module deletes its GL objects while
/// the context stays current and creates them again on the next use; failed features try again (fallback::reset, a
/// new context alone does not). The context gets a new number. Does nothing without a context.
void rebuild();
/// Development (the GLSL files changed while the game runs, glslWatch): as rebuild, but the modules whose objects come
/// from data alone (Objects::FromData) keep them, and the context keeps its number
void rebuildShaders();
/// Number of the current context: 0 before the first, changes with every new one
unsigned getId();
/// The current context has the extension with exactly this name (e.g. GL_ARB_timer_query), false without a context
bool hasExtension(const std::string& name);

/// What the GL objects of a module are made from
enum class Objects
{
    /// Shaders among them: released on every rebuild
    FromShaders,
    /// Data alone (textures of images): kept by rebuildShaders
    FromData
};
/// Registers the release function of a module (once per module, e.g. when it creates its first GL object).
/// contextCurrent: true delete the objects (the context is still current), false only forget them. Owners of type
/// gl::Handle (GlHandle.h) tell this apart themselves: the module resets them in both cases.
/// Afterwards the module creates its objects again when it needs them.
void addReleaser(std::function<void(bool contextCurrent)> release, Objects objects = Objects::FromShaders);

} // namespace graphicsMod::glContext
