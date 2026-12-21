// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "WindowIcon.h"
#include <string>

#ifdef _WIN32
#    include <windows.h>
#else
#    include <dlfcn.h>
#endif

namespace graphicsMod::windowIcon {

namespace {
#ifdef _WIN32
    constexpr const char* SDL_LIBRARY = "SDL2.dll";
#else
    constexpr const char* SDL_LIBRARY = "libSDL2-2.0.so.0";
#endif

    /// Function `name` of the SDL library, if the video driver has loaded it (never loads it itself)
    template<typename Function>
    Function sdlFunction(const char* name)
    {
#ifdef _WIN32
        HMODULE library = GetModuleHandleA(SDL_LIBRARY);
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): the C interface of a loaded library
        return library ? reinterpret_cast<Function>(GetProcAddress(library, name)) : nullptr;
#else
        void* library = dlopen(SDL_LIBRARY, RTLD_LAZY | RTLD_NOLOAD);
        if(!library)
            return nullptr;
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): the C interface of a loaded library
        auto* function = reinterpret_cast<Function>(dlsym(library, name));
        // (NOLOAD counted one more reference, the driver keeps the library loaded)
        dlclose(library);
        return function;
#endif
    }
} // namespace

void apply()
{
    // The SDL types are opaque here: pointers of SDL_Window, SDL_Surface and SDL_RWops
    using GetCurrentWindow = void* (*)();
    using GetBasePath = char* (*)();
    using FreeMemory = void (*)(void*);
    using RwFromFile = void* (*)(const char*, const char*);
    using LoadBmpRw = void* (*)(void*, int);
    using SetWindowIcon = void (*)(void*, void*);
    using FreeSurface = void (*)(void*);
    const auto getCurrentWindow = sdlFunction<GetCurrentWindow>("SDL_GL_GetCurrentWindow");
    const auto getBasePath = sdlFunction<GetBasePath>("SDL_GetBasePath");
    const auto freeMemory = sdlFunction<FreeMemory>("SDL_free");
    const auto rwFromFile = sdlFunction<RwFromFile>("SDL_RWFromFile");
    const auto loadBmpRw = sdlFunction<LoadBmpRw>("SDL_LoadBMP_RW");
    const auto setWindowIcon = sdlFunction<SetWindowIcon>("SDL_SetWindowIcon");
    const auto freeSurface = sdlFunction<FreeSurface>("SDL_FreeSurface");
    if(!getCurrentWindow || !getBasePath || !freeMemory || !rwFromFile || !loadBmpRw || !setWindowIcon || !freeSurface)
        return;
    void* window = getCurrentWindow();
    char* basePath = getBasePath();
    if(!window || !basePath)
    {
        freeMemory(basePath);
        return;
    }
    const std::string path = std::string(basePath) + FILE_NAME;
    freeMemory(basePath);
    void* file = rwFromFile(path.c_str(), "rb");
    // (closes the file itself: freesrc 1)
    void* icon = file ? loadBmpRw(file, 1) : nullptr;
    if(!icon)
        return;
    setWindowIcon(window, icon);
    freeSurface(icon);
}

} // namespace graphicsMod::windowIcon
