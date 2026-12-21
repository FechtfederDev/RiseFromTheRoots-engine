// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "driver/KeyEvent.h"
#include "enum_cast.hpp"
#include <SDL.h>

/// Special key of an SDL key, Invalid for the keys of characters
inline KeyType getKeyType(const SDL_Keycode key)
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
