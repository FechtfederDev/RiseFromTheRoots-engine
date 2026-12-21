// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

struct GraphicsModSettings;

namespace graphicsMod {

/// Main switch of the whole new look (setting new_look): HD graphics, world look with all its shaders (water,
/// terrain, coast, lava, ground details, cast shadows, soft roads), the overlay font (if chosen, switch
/// overlay_font_shown) and the theme of the interface (if chosen, switch ui_theme) together, as the all key of the mod
/// (graphicsMod::modKeys). For the players the options menu switches the graphics of it alone (setGraphicsOn), the font
/// and the interface have switches of their own (graphicsMod::playerOptions). Display only: nothing in game state,
/// savegames, replays or network changes. The single switches (HD per area, look, water, ...) stay as developer
/// switches and keep their values, the main switch only shows or hides the measures.
namespace newLook {

    /// True if there is something to switch: an HD package, a look or a shader, or an overlay font is loaded, or the
    /// theme of the interface is chosen. Without them, and always without graphics (graphicsMod::withoutGraphics), the
    /// game is the original and the options menu entry has no effect.
    bool isAvailable();
    /// A package of the mod is loaded: HD graphics, a look (or its shaders) or an overlay font
    bool hasPackage();
    /// True if any measure is shown (as the all key counts it). Without anything available: false.
    bool isOn();
    /// Target of the all key (graphicsMod::modKeys): true to switch on. Only loaded parts count: if any of them is
    /// shown, all go off.
    bool getAllTarget(bool hdLoaded, bool hdShown, bool lookLoaded, bool lookShown, bool fontLoaded = false,
                      bool fontShown = false, bool uiChosen = false, bool uiShown = false);
    /// Show or hide all measures together. Does nothing for parts that are not loaded.
    void setOn(bool on);
    /// The graphics of the new look alone: HD graphics and the look with its shaders
    bool hasGraphics();
    bool areGraphicsOn();
    void setGraphicsOn(bool on);
    /// The choice of the player (setting new_look): saved with the settings and acting on the graphics alone, the
    /// interface and the font have switches of their own
    void choose(GraphicsModSettings& settings, bool on);
    /// At start: with new_look 0 the graphics are hidden (the single switches are kept for switching on again). On the
    /// first start (no switch in the settings) with a package of the mod loaded the settings get the recommended look.
    /// After a first start without one they get it on the next start with a package, but for what the player changed.
    /// The colour world is always the one of the recommended look, it has no entry in a menu of the players (another
    /// one only with the developer menu).
    void applyAtStart(GraphicsModSettings& settings);
    /// Every saved switch to its default (switches::restoreDefaults), with a package of the mod loaded (HD, look or
    /// overlay font) to the recommended look (reg::RECOMMENDED). Without a package the game stays the original.
    void restoreDefaults(GraphicsModSettings& settings);

    /// A part of the new look the player chooses with a switch of its own, shown or hidden by the main switch and the
    /// all key (graphicsMod::modKeys). Defined by the adapter (SwitchHooks.cpp), which knows the interface and the
    /// font, so the main switch and the keys know none.
    struct PartHooks
    {
        bool (*isChosen)();
        bool (*isShown)();
        void (*setShown)(bool shown);
    };
    /// The theme of the interface (switch ui_theme)
    const PartHooks& getInterfaceHooks();
    /// The overlay font (switch overlay_font_shown), chosen only if it is loaded
    const PartHooks& getFontHooks();

} // namespace newLook
} // namespace graphicsMod
