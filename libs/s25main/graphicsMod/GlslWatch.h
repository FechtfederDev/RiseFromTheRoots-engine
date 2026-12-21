// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <chrono>
#include <string>

/// Development (switch glsl_reload): the game watches the GLSL files of the mod while it runs. A saved change of a
/// shader shows within a second, without a new build and without leaving the game: the files are read again and the
/// shaders built anew (graphicsMod::glContext::rebuildShaders, the HD textures stay). A changed shader that does not
/// compile is not taken: the shaders of before stay, the log and a notice tell why. With the switch off no file is
/// looked at.
namespace graphicsMod::glslWatch {

/// Shortest time between two looks at the files
constexpr std::chrono::milliseconds CHECK_INTERVAL{500};

/// Once per frame before anything is drawn, in the GL context of the game
void poll();
/// The check of the files read again (glsl::reloadChecked): compiles the text of a vertex or fragment shader (by the
/// end of its path) in the current GL context, throws std::runtime_error with the log of the driver if it does not
/// compile. Other files pass.
void checkCompiles(const std::string& path, const std::string& text);

} // namespace graphicsMod::glslWatch
