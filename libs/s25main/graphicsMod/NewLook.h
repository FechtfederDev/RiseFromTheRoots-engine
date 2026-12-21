// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

struct GraphicsModSettings;

namespace graphicsMod {

/// Main switch of the whole new look (setting new_look): HD graphics, world look with all its shaders (water,
/// terrain, coast, lava, ground details, cast shadows, soft roads), the overlay font and the theme of the interface
/// (if chosen, switch ui_theme) together. The all key of
/// the mod (graphicsMod::modKeys) and the options menu use the same state. Display only: nothing in game state,
/// savegames, replays or network changes. The single switches (HD per area, look, water, ...) stay as developer
/// switches and keep their values, the main switch only shows or hides the measures.
namespace newLook {

    /// True if there is something to switch: an HD package, a look or a shader, or an overlay font is loaded, or the
    /// theme of the interface is chosen. Without them the game is the original and the options menu entry has no
    /// effect.
    bool isAvailable();
    /// True if any measure is shown (as the all key counts it). Without anything available: false.
    bool isOn();
    /// Target of the all key (graphicsMod::modKeys): true to switch on. Only loaded parts count: if any of them is
    /// shown, all go off.
    bool getAllTarget(bool hdLoaded, bool hdShown, bool lookLoaded, bool lookShown, bool fontLoaded = false,
                      bool fontShown = false, bool uiChosen = false, bool uiShown = false);
    /// Show or hide all measures together. Does nothing for parts that are not loaded.
    void setOn(bool on);
    /// Texts of the options menu in the language of the game. Label with a colon for the menu of the main window.
    std::string getTitle(bool colon);
    std::string getTooltip(bool available);
    /// At start: with new_look 0 all measures are hidden (the single switches are kept for switching on again). On the
    /// first start (no switch in the settings) with a package of the mod loaded the settings get the recommended look.
    void applyAtStart(GraphicsModSettings& settings);
    /// Every saved switch to its default (switches::restoreDefaults), with a package of the mod loaded (HD, look or
    /// overlay font) to the recommended look (reg::RECOMMENDED). Without a package the game stays the original.
    void restoreDefaults(GraphicsModSettings& settings);

    /// The theme of the interface as a part of the new look: chosen in the menu (switch ui_theme), shown or hidden by
    /// the main switch and the all key (graphicsMod::modKeys). Defined by the adapter (SwitchHooks.cpp), which knows
    /// the interface, so the main switch and the keys know none.
    struct InterfaceHooks
    {
        bool (*isChosen)();
        bool (*isShown)();
        void (*setShown)(bool shown);
    };
    const InterfaceHooks& getInterfaceHooks();

} // namespace newLook
} // namespace graphicsMod
