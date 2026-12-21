// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlFramebuffer.h"
#include "Fallback.h"

namespace graphicsMod::glFramebuffer {

namespace {
    template<typename T>
    bool loadFn(const GlProcLoader& loader, T& fn, const std::string& name)
    {
        void* ptr = loader(name);
        if(!ptr)
            ptr = loader(name + "EXT");
        fn = reinterpret_cast<T>(ptr);
        return ptr != nullptr;
    }
} // namespace

bool Functions::load(const GlProcLoader& loader)
{
    return loader && loadFn(loader, genFramebuffers, "glGenFramebuffers")
           && loadFn(loader, deleteFramebuffers, "glDeleteFramebuffers")
           && loadFn(loader, bindFramebuffer, "glBindFramebuffer")
           && loadFn(loader, checkFramebufferStatus, "glCheckFramebufferStatus")
           && loadFn(loader, framebufferTexture2D, "glFramebufferTexture2D")
           && loadFn(loader, framebufferRenderbuffer, "glFramebufferRenderbuffer")
           && loadFn(loader, genRenderbuffers, "glGenRenderbuffers")
           && loadFn(loader, deleteRenderbuffers, "glDeleteRenderbuffers")
           && loadFn(loader, bindRenderbuffer, "glBindRenderbuffer")
           && loadFn(loader, renderbufferStorage, "glRenderbufferStorage");
}

bool Functions::isComplete(const std::string& what) const
{
    return !fallback::isForced(fallback::Step::Framebuffer, what)
           && checkFramebufferStatus(FRAMEBUFFER) == FRAMEBUFFER_COMPLETE;
}

} // namespace graphicsMod::glFramebuffer
