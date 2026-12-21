// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "driver/WindowDriver.h"
#include <SDL.h>
#include <algorithm>

/// Vertical sync and the state of an SDL window for the SDL2 driver
class SdlWindowWatch : public IWindowDriver
{
public:
    bool setVSync(bool enabled) override { return SDL_GL_SetSwapInterval(enabled ? 1 : 0) == 0; }

    WindowState getWindowState() const override
    {
        WindowState state = state_;
        state.timeSinceInput = std::chrono::milliseconds(SDL_GetTicks() - lastInputTicks_);
        return state;
    }

protected:
    /// To be called for every event before it is handled
    void watchEvent(const SDL_Event& ev, SDL_Window* window)
    {
        // Keyboard, mouse, controller and touch
        if(ev.type >= SDL_KEYDOWN && ev.type < SDL_CLIPBOARDUPDATE)
            lastInputTicks_ = SDL_GetTicks();
        else if(ev.type == SDL_WINDOWEVENT)
            update(window);
    }

private:
    /// Read the state of the window and of its display
    void update(SDL_Window* window)
    {
        const auto flags = SDL_GetWindowFlags(window);
        const bool hasFocus = (flags & SDL_WINDOW_INPUT_FOCUS) != 0;
        // A window that never got the focus (e.g. without a window system) counts as seen
        hadFocus_ = hadFocus_ || hasFocus;
        state_.isHidden = hadFocus_ && (flags & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN)) != 0;
        state_.isInBackground = hadFocus_ && !hasFocus;
        SDL_DisplayMode mode;
        const int display = SDL_GetWindowDisplayIndex(window);
        state_.refreshRate = (display >= 0 && SDL_GetCurrentDisplayMode(display, &mode) == 0) ?
                               static_cast<unsigned>(std::max(0, mode.refresh_rate)) :
                               0u;
    }

    WindowState state_;
    bool hadFocus_ = false;
    /// SDL_GetTicks of the last input of the player
    Uint32 lastInputTicks_ = 0;
};
