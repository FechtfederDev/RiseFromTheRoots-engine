// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlContext.h"
#include "Fallback.h"
#include "GlState.h"
#include "WindowIcon.h"
#include <glad/glad.h>
#include <vector>

namespace graphicsMod::glContext {

namespace {
    /// Number of the current context and of the next one, constant initialized and never destroyed: the owners of GL
    /// objects (gl::Handle) ask for it when static objects are destroyed during exit
    unsigned currentId = 0;
    unsigned nextId = 1;
    /// Objects of the modules may exist in the current context (not released since it was created)
    bool holding = false;

    struct Modules
    {
        std::function<void*(const std::string&)> loader;
        std::vector<std::function<void(bool)>> releasers;
        /// What the objects of each releaser are made from
        std::vector<Objects> objects;
    };
    /// Constructed before main, so it outlives the modules created later, which may register while objects of the
    /// game are destroyed during exit
    Modules modules;

    void releaseAll(bool contextCurrent, bool keepData = false)
    {
        // (copies: a release function may register another module)
        const std::vector<std::function<void(bool)>> releasers = modules.releasers;
        const std::vector<Objects> objects = modules.objects;
        for(size_t i = 0; i < releasers.size(); i++)
        {
            if(!keepData || objects[i] != Objects::FromData)
                releasers[i](contextCurrent);
        }
    }
} // namespace

void created(std::function<void*(const std::string&)> loader)
{
    modules.loader = std::move(loader);
    if(holding)
    {
        // The old context is gone: its objects are only forgotten (gl::Handle deletes only in the current one)
        currentId = 0;
        releaseAll(false);
    }
    currentId = nextId++;
    holding = true;
    // The GL state of the new context is not known yet (and glad may have loaded new pointers)
    glState::install();
    // (the driver has just set the built-in icon of the new window)
    windowIcon::apply();
}

void destroying()
{
    if(holding)
        releaseAll(true);
    holding = false;
    currentId = 0;
    modules.loader = {};
}

void rebuild()
{
    if(!holding)
        return;
    // With new shaders every feature that failed may try again
    fallback::reset();
    releaseAll(true);
    currentId = nextId++;
}

const std::function<void*(const std::string&)>& getProcLoader()
{
    return modules.loader;
}

unsigned getId()
{
    return currentId;
}

bool hasExtension(const std::string& name)
{
    const auto* extensions = reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
    if(!extensions || name.empty())
        return false;
    // (whole names only: one name can be the start of another)
    const std::string all = " " + std::string(extensions) + " ";
    return all.find(" " + name + " ") != std::string::npos;
}

void rebuildShaders()
{
    if(!holding)
        return;
    fallback::reset();
    releaseAll(true, true);
}

void addReleaser(std::function<void(bool contextCurrent)> release, const Objects objects)
{
    modules.releasers.push_back(std::move(release));
    modules.objects.push_back(objects);
}

} // namespace graphicsMod::glContext
