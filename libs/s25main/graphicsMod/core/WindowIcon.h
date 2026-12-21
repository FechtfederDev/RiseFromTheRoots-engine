// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

/// The window icon of the mod: the video driver (SDL2) sets the built-in icon of RttR when it creates the window. A
/// window_icon.bmp next to the program (put there by the installation of the mod) replaces it, through the SDL library
/// the driver has loaded, looked up at run time: no driver changes, without the file or SDL nothing happens.
namespace graphicsMod::windowIcon {

/// File next to the program whose picture becomes the window icon
constexpr const char* FILE_NAME = "window_icon.bmp";

/// Replaces the icon of the current GL window by FILE_NAME, if both exist (glContext::created)
void apply();

} // namespace graphicsMod::windowIcon
