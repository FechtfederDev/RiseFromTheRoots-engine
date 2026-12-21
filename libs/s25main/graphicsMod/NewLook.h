// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

struct GraphicsModSettings;

namespace graphicsMod {

/// Main switch of the whole new look (setting new_look): HD graphics, world look with all its shaders (water,
/// terrain, coast, lava, ground details, contact shadows, soft roads) and the overlay font together. The all key of
/// the mod (graphicsMod::modKeys) and the options menu use the same state. Display only: nothing in game state,
/// savegames, replays or network changes. The single switches (HD per area, look, water, ...) stay as developer
/// switches and keep their values, the main switch only shows or hides the measures.
namespace newLook {

    /// True if there is something to switch: an HD package, a look or a shader, or an overlay font is loaded. Without
    /// them the game is the original and the options menu entry has no effect.
    bool isAvailable();
    /// True if any measure is shown (as the all key counts it). Without anything available: false.
    bool isOn();
    /// Target of the all key (graphicsMod::modKeys): true to switch on. Only loaded parts count: if any of them is
    /// shown, all go off.
    bool getAllTarget(bool hdLoaded, bool hdShown, bool lookLoaded, bool lookShown, bool fontLoaded = false,
                      bool fontShown = false);
    /// Show or hide all measures together. Does nothing for parts that are not loaded.
    void setOn(bool on);
    /// Texts of the options menu in the language of the game. Label with a colon for the menu of the main window.
    std::string getTitle(bool colon);
    std::string getTooltip(bool available);
    /// At start: with new_look 0 all measures are hidden (the single switches are kept for switching on again)
    void applyAtStart(const GraphicsModSettings& settings);

} // namespace newLook
} // namespace graphicsMod
