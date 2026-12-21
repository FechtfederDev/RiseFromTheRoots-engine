// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "VideoSDL2.h"
#include "RTTR_Assert.h"
#include "driver/Interface.h"
#include "driver/VideoDriverLoaderInterface.h"
#include "driver/VideoInterface.h"
#include "enum_cast.hpp"
#include "helpers/LSANUtils.h"
#include "helpers/containerUtils.h"
#include "icon.h"
#include "openglCfg.hpp"
#include <s25util/utf8.h>
#include <boost/nowide/iostream.hpp>
#include <SDL.h>
#include <SDL_hints.h>
#include <SDL_video.h>
#include <algorithm>
#include <memory>
#include <string>

#ifdef _WIN32
#    include <boost/nowide/convert.hpp>
#    ifndef WIN32_LEAN_AND_MEAN
#        define WIN32_LEAN_AND_MEAN
#    endif
#    include <windows.h> // Avoid "Windows headers require the default packing option" due to SDL2
#    include <SDL_syswm.h>
#endif // _WIN32
#if RTTR_OGL_GL4ES
#    include <gl4esinit.h>
#endif

namespace {

/// Check that the (SDL) call returns success or print the error
/// Can be used in conditions: if(CHECK_SDL(SDL_Foo()))
bool CHECK_SDL(int sdlResult)
{
    if(sdlResult >= 0)
        return true;
    VideoSDL2::printError();
    return false;
}

template<typename T>
struct SDLMemoryDeleter
{
    void operator()(T* p) const { SDL_free(p); }
};

template<typename T>
using SDL_memory = std::unique_ptr<T, SDLMemoryDeleter<T>>;

void setSpecialKeys(KeyEvent& ke, const SDL_Keymod mod)
{
    ke.ctrl = (mod & KMOD_CTRL);
    ke.shift = (mod & KMOD_SHIFT);
    ke.alt = (mod & KMOD_ALT);
}
void setSpecialKeys(KeyEvent& ke)
{
    setSpecialKeys(ke, SDL_GetModState());
}

/// Special key of an SDL key, Invalid for the keys of characters
KeyType getKeyType(const SDL_Keycode key)
{
    switch(key)
    {
        case SDLK_RETURN: return KeyType::Return;
        case SDLK_SPACE: return KeyType::Space;
        case SDLK_LEFT: return KeyType::Left;
        case SDLK_RIGHT: return KeyType::Right;
        case SDLK_UP: return KeyType::Up;
        case SDLK_DOWN: return KeyType::Down;
        case SDLK_BACKSPACE: return KeyType::Backspace;
        case SDLK_DELETE: return KeyType::Delete;
        case SDLK_LSHIFT:
        case SDLK_RSHIFT: return KeyType::Shift;
        case SDLK_TAB: return KeyType::Tab;
        case SDLK_HOME: return KeyType::Home;
        case SDLK_END: return KeyType::End;
        case SDLK_PAGEUP: return KeyType::PageUp;
        case SDLK_PAGEDOWN: return KeyType::PageDown;
        case SDLK_ESCAPE: return KeyType::Escape;
        case SDLK_PRINTSCREEN: return KeyType::Print;
        default:
            // The 12 function keys
            if(key >= SDLK_F1 && key <= SDLK_F12)
                return static_cast<KeyType>(rttr::enumCast(KeyType::F1) + key - SDLK_F1);
            return KeyType::Invalid;
    }
}
} // namespace

IVideoDriver* CreateVideoInstance(VideoDriverLoaderInterface* CallBack)
{
    return new VideoSDL2(CallBack);
}

void FreeVideoInstance(IVideoDriver* driver)
{
    delete driver;
}

const char* GetDriverName()
{
#if RTTR_OGL_GL4ES
    return "(SDL2) OpenGL-ES gl4es via SDL2-Library";
#else
    return "(SDL2) OpenGL via SDL2-Library";
#endif
}

VideoSDL2::VideoSDL2(VideoDriverLoaderInterface* CallBack)
    : VideoDriver(CallBack), window(nullptr), context(nullptr), isWarpUnreliable_(false)
{}

VideoSDL2::~VideoSDL2()
{
    cleanUp();
}

const char* VideoSDL2::getName() const
{
    return GetDriverName();
}

bool VideoSDL2::initialize()
{
    initialized = false;
    rttr::ScopedLeakDisabler _;
    // Do not emulate mouse events using touch
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    if(CHECK_SDL(SDL_InitSubSystem(SDL_INIT_VIDEO)))
        initialized = true;
    // Wayland applies a warp asynchronously: motion reported meanwhile is relative to the old pointer position
    const char* sdlVideoDriver = SDL_GetCurrentVideoDriver();
    isWarpUnreliable_ = initialized && sdlVideoDriver && std::string(sdlVideoDriver) == "wayland";
    if(isWarpUnreliable_)
    {
        // SDL 3 (also behind sdl2-compat) turns two warps to the center of the window within 30 ms into relative
        // mouse mode while the cursor is hidden: the pointer is locked and moves without the acceleration of the
        // system for the rest of the session. The pointer hold warps towards the center itself
        SDL_SetHint("SDL_MOUSE_EMULATE_WARP_WITH_RELATIVE", "0");
    }

    return initialized;
}

void VideoSDL2::cleanUp()
{
    if(!initialized)
        return;

    if(context)
        SDL_GL_DeleteContext(context);
    if(window)
        SDL_DestroyWindow(window);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    initialized = false;
    pointerHold_.release();
}

void VideoSDL2::updateCurrentSizes()
{
    int w, h, w2, h2;
    SDL_GetWindowSize(window, &w, &h);
    SDL_GL_GetDrawableSize(window, &w2, &h2);
    setNewSize(VideoMode(w, h), Extent(w2, h2));
}

static VideoMode getDesktopSize(SDL_Window* window, VideoMode fallback)
{
    const int display = window ? std::max(0, SDL_GetWindowDisplayIndex(window)) : 0;
    SDL_DisplayMode dskSize;
    if(CHECK_SDL(SDL_GetDesktopDisplayMode(display, &dskSize)))
        return VideoMode(dskSize.w, dskSize.h);
    return fallback;
}

bool VideoSDL2::createScreen(const std::string& title, const VideoMode size, DisplayMode displayMode)
{
    if(!initialized)
        return false;

    // GL-Attributes
    CHECK_SDL(SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, RTTR_OGL_MAJOR));
    CHECK_SDL(SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, RTTR_OGL_MINOR));
    SDL_GLprofile profile;
    if(RTTR_OGL_ES || RTTR_OGL_GL4ES)
        profile = SDL_GL_CONTEXT_PROFILE_ES;
    else if(RTTR_OGL_COMPAT)
        profile = SDL_GL_CONTEXT_PROFILE_COMPATIBILITY;
    else
        profile = SDL_GL_CONTEXT_PROFILE_CORE;

    CHECK_SDL(SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, profile));

    CHECK_SDL(SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8));
    CHECK_SDL(SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8));
    CHECK_SDL(SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8));
    CHECK_SDL(SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1));

    const int wndPos = SDL_WINDOWPOS_CENTERED;
    const unsigned commonFlags = SDL_WINDOW_OPENGL;
    // TODO: Fix GUI scaling with High DPI support enabled.
    // See https://github.com/Return-To-The-Roots/s25client/issues/1621
    // commonFlags |= SDL_WINDOW_ALLOW_HIGHDPI;

    unsigned windowTypeFlag = 0;
    auto requestedSize = size;
    if(displayMode == DisplayMode::Fullscreen)
    {
        windowTypeFlag = SDL_WINDOW_FULLSCREEN;
        requestedSize = findClosestVideoMode(size);
    } else if(displayMode == DisplayMode::BorderlessWindow)
    {
        windowTypeFlag = SDL_WINDOW_BORDERLESS;
        requestedSize = getDesktopSize(nullptr, size);
    } else if(displayMode.resizeable)
        windowTypeFlag = SDL_WINDOW_RESIZABLE;

    window = SDL_CreateWindow(title.c_str(), wndPos, wndPos, requestedSize.width, requestedSize.height,
                              commonFlags | windowTypeFlag);

    if(!window)
    {
        printError();
        // Fallback to borderless fullscreen if unable to set resolution
        if(displayMode == DisplayMode::Fullscreen)
            return createScreen(title, size, DisplayMode::BorderlessWindow);
        // No borderless -> Resizable window as last fallback to at least show something
        if(displayMode == DisplayMode::BorderlessWindow)
            return createScreen(title, size, DisplayMode::Windowed);
        printError();
        return false;
    }

    updateCurrentDisplayMode();
    updateCurrentSizes();

    if(displayMode != DisplayMode::Fullscreen)
        moveWindowToCenter();

    SDL_Surface* iconSurf =
      SDL_CreateRGBSurfaceFrom(image.data(), 48, 48, 32, 48 * 4, 0xFF000000, 0x00FF0000, 0x0000FF00, 0x000000FF);
    if(iconSurf)
    {
        SDL_SetWindowIcon(window, iconSurf);
        SDL_FreeSurface(iconSurf);
    } else
        printError();

    context = SDL_GL_CreateContext(window);

#ifdef _WIN32
    SetWindowTextW(GetConsoleWindow(), boost::nowide::widen(title).c_str());
#endif

    std::fill(keyboard.begin(), keyboard.end(), false);

    SDL_ShowCursor(0);

    return true;
}

bool VideoSDL2::resizeScreen(VideoMode newSize, DisplayMode displayMode)
{
    if(!initialized)
        return false;

    bool centerWindow = false;

    if(displayMode_ != displayMode)
    {
        if(displayMode_ == DisplayMode::Fullscreen || displayMode == DisplayMode::Fullscreen)
        {
            if(!CHECK_SDL(
                 SDL_SetWindowFullscreen(window, (displayMode == DisplayMode::Fullscreen) ? SDL_WINDOW_FULLSCREEN : 0)))
            {
                if(displayMode == DisplayMode::Fullscreen)
                    displayMode = DisplayMode::BorderlessWindow;
            }
        }
        SDL_SetWindowResizable(window,
                               static_cast<SDL_bool>(displayMode == DisplayMode::Windowed && displayMode.resizeable));
        SDL_SetWindowBordered(window, static_cast<SDL_bool>(displayMode == DisplayMode::Windowed));

        updateCurrentDisplayMode();
        centerWindow = true;
    }
    if(displayMode_ == DisplayMode::BorderlessWindow)
        newSize = getDesktopSize(nullptr, newSize);
    if(newSize != getWindowSize())
    {
        if(displayMode_ == DisplayMode::Fullscreen)
        {
            auto const targetMode = findClosestVideoMode(newSize);
            SDL_DisplayMode target;
            target.w = targetMode.width;
            target.h = targetMode.height;
            target.format = 0;       // don't care
            target.refresh_rate = 0; // don't care
            target.driverdata = nullptr;
            // Explicitly change the window size to avoid a bug with SDL reporting the wrong size until alt+tab
            SDL_SetWindowSize(window, target.w, target.h);
            if(!CHECK_SDL(SDL_SetWindowDisplayMode(window, &target)))
                return false;
        } else
        {
            SDL_SetWindowSize(window, newSize.width, newSize.height);
            centerWindow = true;
        }
        updateCurrentSizes();
    }
    if(centerWindow)
        moveWindowToCenter();

    return true;
}

void VideoSDL2::printError()
{
    printError(SDL_GetError());
}

void VideoSDL2::printError(const std::string& msg)
{
    boost::nowide::cerr << msg << std::endl;
}

void VideoSDL2::showErrorMessage(const std::string& title, const std::string& message)
{
    // window==nullptr is okay too ("no parent")
#ifdef __linux__
    // When using window, SDL will try to use a system tool like "zenity" which isn't always installed on every distro
    // so rttr will crash. But without a window it will use an x11 backend that should be available on x11 AND wayland
    // for compatibility reasons
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title.c_str(), message.c_str(), nullptr);
#else
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title.c_str(), message.c_str(), window);
#endif
}

void VideoSDL2::handlePaste()
{
    if(!SDL_HasClipboardText())
        return;

    SDL_memory<char> text(SDL_GetClipboardText());
    if(!text || *text == '\0') // empty string indicates error
        printError(text ? SDL_GetError() : "Paste failed.");

    for(const char32_t c : s25util::utf8to32(text.get()))
        CallBack->msgKeyDown(KeyEvent(c));
}

void VideoSDL2::destroyScreen()
{
    cleanUp();
}

bool VideoSDL2::swapBuffers()
{
    SDL_GL_SwapWindow(window);
    return true;
}

bool VideoSDL2::messageLoop()
{
    SDL_Event ev;
    while(SDL_PollEvent(&ev))
    {
        switch(ev.type)
        {
            default: break;

            case SDL_QUIT: return false;
            case SDL_WINDOWEVENT:
            {
                if(ev.window.event == SDL_WINDOWEVENT_RESIZED)
                {
                    updateCurrentDisplayMode();
                    VideoMode newSize(ev.window.data1, ev.window.data2);
                    if(newSize != getWindowSize())
                    {
                        updateCurrentSizes();
                        CallBack->windowResized();
                    }
                } else if(ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST && pointerHold_.isHeld())
                {
                    // The release of the button may go to another window
                    mouse_xy.pos = pointerHold_.release();
                }
            }
            break;

            case SDL_KEYDOWN:
            {
                if(ev.key.keysym.sym == SDLK_v && (SDL_GetModState() & KMOD_CTRL))
                {
                    handlePaste();
                    continue;
                }
                KeyEvent ke;
                ke.kt = getKeyType(ev.key.keysym.sym);
                setSpecialKeys(ke, SDL_Keymod(ev.key.keysym.mod));

                if(ke.kt != KeyType::Invalid)
                    CallBack->msgKeyDown(ke);
                else if(ke.alt || ke.ctrl)
                {
                    // Handle shortcuts (CTRL+x, ALT+y)
                    // but not possible combinations (ALT+0054)
                    const SDL_Keycode keycode = ev.key.keysym.sym;
                    if(keycode >= 'a' && keycode <= 'z')
                    {
                        ke.kt = KeyType::Char;
                        ke.c = static_cast<char32_t>(keycode);
                        CallBack->msgKeyDown(ke);
                    }
                }
            }
            break;
            case SDL_KEYUP:
            {
                KeyEvent ke(getKeyType(ev.key.keysym.sym));
                setSpecialKeys(ke, SDL_Keymod(ev.key.keysym.mod));
                if(ke.kt != KeyType::Invalid)
                    CallBack->msgKeyUp(ke);
            }
            break;
            case SDL_TEXTINPUT:
            {
                const std::u32string text = s25util::utf8to32(ev.text.text);
                KeyEvent ke(0);
                setSpecialKeys(ke);
                for(char32_t c : text)
                {
                    ke.c = c;
                    CallBack->msgKeyDown(ke);
                }
                break;
            }
            case SDL_MOUSEBUTTONDOWN:
                mouse_xy.pos = GetEventPos(ev.button.x, ev.button.y);

                switch(ev.button.button)
                {
                    case SDL_BUTTON_LEFT:
                        mouse_xy.ldown = true;
                        CallBack->msgLeftDown(mouse_xy);
                        break;

                    case SDL_BUTTON_RIGHT:
                        mouse_xy.rdown = true;
                        CallBack->msgRightDown(mouse_xy);
                        break;

                    case SDL_BUTTON_MIDDLE:
                        mouse_xy.mdown = true;
                        CallBack->msgMiddleDown(mouse_xy);
                        break;
                }
                break;
            case SDL_MOUSEBUTTONUP:
                mouse_xy.pos = GetEventPos(ev.button.x, ev.button.y);

                switch(ev.button.button)
                {
                    case SDL_BUTTON_LEFT:
                        mouse_xy.ldown = false;
                        CallBack->msgLeftUp(mouse_xy);
                        break;

                    case SDL_BUTTON_RIGHT:
                        mouse_xy.rdown = false;
                        CallBack->msgRightUp(mouse_xy);
                        break;

                    case SDL_BUTTON_MIDDLE:
                        mouse_xy.mdown = false;
                        CallBack->msgMiddleUp(mouse_xy);
                        break;
                }
                if(!mouse_xy.ldown && !mouse_xy.rdown && !mouse_xy.mdown)
                    ReleasePointer();
                break;
            case SDL_MOUSEWHEEL:
            {
                // Several events of a fast turn are often read in one frame: the time of the event keeps their gaps
                mouse_xy.time = ev.wheel.timestamp;
                int y = ev.wheel.y;
                if(ev.wheel.direction == SDL_MOUSEWHEEL_FLIPPED)
                    y = -y;
                if(y > 0)
                    CallBack->msgWheelUp(mouse_xy);
                else if(y < 0)
                    CallBack->msgWheelDown(mouse_xy);
            }
            break;
            case SDL_MOUSEMOTION:
            {
                const Position screenPos(ev.motion.x, ev.motion.y);
                const auto newPos = pointerHold_.isHeld() ?
                                      pointerHold_.move(screenPos, getGuiScale(), getRenderSize()) :
                                      getGuiScale().screenToView(screenPos);
                const VideoMode windowSize = getWindowSize();
                // Keep the held system pointer away from the edge of the window, where its motion would end
                if(const auto target = pointerHold_.recenter(Extent(windowSize.width, windowSize.height)))
                    SDL_WarpMouseInWindow(window, target->x, target->y);
                // Avoid duplicate events especially when warping the mouse
                if(newPos != mouse_xy.pos)
                {
                    mouse_xy.pos = newPos;
                    const bool isDragging =
                      (mouse_xy.ldown || mouse_xy.rdown || mouse_xy.mdown) && mouse_xy.num_tfingers == 0;
                    pointerHold_.beginMotion(screenPos, isDragging);
                    CallBack->msgMouseMove(mouse_xy);
                    pointerHold_.endMotion();
                }
            }
            break;
            case SDL_FINGERDOWN:
            {
                VideoMode wnSize = getWindowSize();
                mouse_xy.pos = getGuiScale().screenToView(Position(static_cast<int>(ev.tfinger.x * wnSize.width),
                                                                   static_cast<int>(ev.tfinger.y * wnSize.height)));
                mouse_xy.ldown = true;
                mouse_xy.num_tfingers++;
                CallBack->msgLeftDown(mouse_xy);
                break;
            }
            case SDL_FINGERUP:
            {
                VideoMode wnSize = getWindowSize();
                mouse_xy.pos = getGuiScale().screenToView(Position(static_cast<int>(ev.tfinger.x * wnSize.width),
                                                                   static_cast<int>(ev.tfinger.y * wnSize.height)));
                mouse_xy.ldown = false;
                CallBack->msgLeftUp(mouse_xy);
                mouse_xy.num_tfingers--; // Dirty way to count leftUp as touch event without extra isTouch bool
                break;
            }
            case SDL_FINGERMOTION:
            {
                VideoMode wnSize = getWindowSize();
                const auto newPos = getGuiScale().screenToView(Position(
                  static_cast<int>(ev.tfinger.x * wnSize.width), static_cast<int>(ev.tfinger.y * wnSize.height)));

                if(newPos != mouse_xy.pos)
                {
                    mouse_xy.pos = newPos;
                    CallBack->msgMouseMove(mouse_xy);
                }
                break;
            }
            case SDL_MULTIGESTURE:
            {
                if(std::fabs(ev.mgesture.dDist) > 0.001)
                {
                    mouse_xy.time = ev.mgesture.timestamp;
                    if(ev.mgesture.dDist > 0)
                        CallBack->msgWheelUp(mouse_xy);
                    else
                        CallBack->msgWheelDown(mouse_xy);
                }
                break;
            }
        }
    }

    return true;
}

unsigned long VideoSDL2::getTickCount() const
{
    return SDL_GetTicks();
}

std::vector<VideoMode> VideoSDL2::listVideoModes() const
{
    int display = SDL_GetWindowDisplayIndex(window);
    if(display < 0)
        display = 0;
    std::vector<VideoMode> videoModes;
    for(int i = SDL_GetNumDisplayModes(display) - 1; i >= 0; --i)
    {
        SDL_DisplayMode mode;
        if(SDL_GetDisplayMode(display, i, &mode) != 0)
            printError();
        else
        {
            VideoMode vm(mode.w, mode.h);
            if(!helpers::contains(videoModes, vm))
                videoModes.push_back(vm);
        }
    }
    return videoModes;
}

OpenGL_Loader_Proc VideoSDL2::getLoaderFunction() const
{
#if RTTR_OGL_GL4ES
    return gl4es_GetProcAddress;
#else
    return SDL_GL_GetProcAddress;
#endif
}

void VideoSDL2::setMousePos(Position pos)
{
    mouse_xy.pos = pos;
    if(isWarpUnreliable_ && pointerHold_.warp(pos))
        return;
    const auto screenPos = getGuiScale().viewToScreen(pos);
    SDL_WarpMouseInWindow(window, screenPos.x, screenPos.y);
}

Position VideoSDL2::GetEventPos(int screenX, int screenY) const
{
    if(pointerHold_.isHeld())
        return mouse_xy.pos;
    return getGuiScale().screenToView(Position(screenX, screenY));
}

void VideoSDL2::ReleasePointer()
{
    if(!pointerHold_.isHeld())
        return;
    mouse_xy.pos = pointerHold_.release();
    const auto screenPos = getGuiScale().viewToScreen(mouse_xy.pos);
    SDL_WarpMouseInWindow(window, screenPos.x, screenPos.y);
}

KeyEvent VideoSDL2::getModKeyState() const
{
    KeyEvent ke;
    setSpecialKeys(ke);
    return ke;
}

void* VideoSDL2::getMapPointer() const
{
#ifdef WIN32
    SDL_SysWMinfo wmInfo;
    SDL_VERSION(&wmInfo.version);
    SDL_GetWindowWMInfo(window, &wmInfo);
    // return (void*)wmInfo.info.win.window;
    return (void*)wmInfo.info.win.window;
#else
    return nullptr;
#endif
}

void VideoSDL2::moveWindowToCenter()
{
    SDL_PumpEvents(); // Let window system run update events/initialization
    const int display = window ? std::max(0, SDL_GetWindowDisplayIndex(window)) : 0;

    SDL_Rect usableBounds;
    CHECK_SDL(SDL_GetDisplayUsableBounds(display, &usableBounds));
    int top, left, bottom, right;
    if(!CHECK_SDL(SDL_GetWindowBordersSize(window, &top, &left, &bottom, &right)))
        top = left = bottom = right = 0;
    auto wndOuterSize = getWindowSize();
    wndOuterSize.width += left + right;
    wndOuterSize.height += top + bottom;
    if(usableBounds.w < wndOuterSize.width || usableBounds.h < wndOuterSize.height)
    {
        SDL_SetWindowSize(window, usableBounds.w - left - right, usableBounds.h - top - bottom);
        updateCurrentSizes();
        wndOuterSize.width = usableBounds.w;
        wndOuterSize.height = usableBounds.h;
    }
    const int x = usableBounds.x + (usableBounds.w - wndOuterSize.width) / 2 + left;
    const int y = usableBounds.y + (usableBounds.h - wndOuterSize.height) / 2 + top;
    SDL_SetWindowPosition(window, x, y);
}

void VideoSDL2::updateCurrentDisplayMode()
{
    RTTR_Assert(window);
    const auto flags = SDL_GetWindowFlags(window);
    if(flags & SDL_WINDOW_FULLSCREEN)
        displayMode_ = DisplayMode::Fullscreen;
    else if((flags & SDL_WINDOW_BORDERLESS) != 0)
        displayMode_ = DisplayMode::BorderlessWindow;
    else
        displayMode_ = DisplayMode::Windowed;
    displayMode_.resizeable = (flags & SDL_WINDOW_RESIZABLE) != 0;
}
