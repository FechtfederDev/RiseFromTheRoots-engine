// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

class Window;

/// Notice of the main menu that the game was started with the graphics mod but has no graphics set to show: why it
/// looks like the original, the folder the graphics belong in and how to get them there.
namespace graphicsMod::uiMissingGraphics {

/// Folder the start found no usable graphics set in (relative to the current directory or absolute), empty: no notice
void setFolder(const std::string& folder);

/// To call when the main menu has its controls: shows the notice a moment later, once for each setFolder. Never with a
/// graphics set loaded, also while it is hidden, or with reproducible frames (devConfig::isReproducible).
void addTo(Window& mainMenu);

} // namespace graphicsMod::uiMissingGraphics
