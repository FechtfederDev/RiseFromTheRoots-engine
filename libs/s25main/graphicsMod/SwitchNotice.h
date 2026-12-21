// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <utility>
#include <vector>

/// Short notice in game after a key of the graphics mod (graphicsMod::modKeys) switched something, e.g. "HD
/// textures on". One line at the top of the screen, replaced by the next notice, gone after a few seconds. Only the
/// keys show it: switching over the capture control channel does not, so captured images stay unchanged. Besides, it
/// tells once that a feature failed and draws as the original (graphicsMod::fallback).
namespace graphicsMod { namespace switchNotice {

    /// Show text from now on (replaces a shown notice)
    void show(const std::string& text);
    /// Draw the notice if one is shown; call after everything else of the game screen. Shows the failures of the
    /// fallback not shown yet first.
    void draw();
    /// Drop a shown notice
    void clear();

    /// Text for the HD graphics (shown = now on)
    std::string hdText(bool shown);
    /// Text for the world look, error non-empty: the look is not available (reason, shortened)
    std::string lookText(bool shown, const std::string& error);
    /// Text for all effects together (HD graphics and shaders), error as for lookText
    std::string allText(bool shown, const std::string& error);
    /// Text for features that failed (fallback::takeUnreported: key of the register or name, error), e.g. "Water
    /// shader not available: <reason>"; empty if none
    std::string failureText(const std::vector<std::pair<std::string, std::string>>& failures);
    /// Text for a single switch with this name (already in the language of the game), e.g. "Coast on"
    std::string switchText(const std::string& name, bool shown);

}} // namespace graphicsMod::switchNotice
