// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <optional>
#include <string>

struct GraphicsModSettings;
struct KeyEvent;

/// Keys of the graphics mod in game. Display only: they switch what is drawn, nothing in game state, savegames,
/// replays or network. Keys and the feature of the feature key come from the settings (GraphicsModSettings):
///  - all key (default F5): all effects together, the HD graphics and the shaders (world look with water, terrain and
///    coast). If any of them is on, all go off, otherwise all go on. So if they differ, the first press switches all
///    off and the next one all on. The overlay font (overlay_font) counts as a third part, it goes with the others.
///  - HD key (default F6): opens and closes the console of the mod, for development its menu (getWindowOfHdKey)
///  - shader key (default F7): the shaders, only with the developer menu (dev_menu)
///  - feature key (default F4): a single feature, see Feature, only with the developer menu (dev_menu)
/// A key only acts without Ctrl and Shift and only while the mod has something to switch for it (a look package for the
/// shaders). Otherwise it goes on to the game as without the mod: F6 and F7 then keep their meaning in the cheat mode
/// of RttR. Without the developer menu the shader and feature keys always go on to the game: players switch the new
/// look only as a whole. Every key switches a switch of the register (graphicsMod::switches): whether something is
/// loaded for it and the value it gets when switched on come from there (Entry::onValue), so the keys know no feature.
namespace graphicsMod { namespace modKeys {

    enum class Action
    {
        None,
        All,
        Hd,
        Shaders,
        Feature
    };

    /// Features of the feature key. Those of the shaders are visible only while the shaders are on, those of the HD
    /// graphics only while the HD graphics are on.
    enum class Feature
    {
        Terrain, ///< terrain shader ("terrain")
        Water,   ///< water shader ("water")
        Blend,   ///< soft transitions between terrains, off: original edges ("blend", terrain_blend 0)
        Shore, ///< soft beaches and soft edge of the water, off: soft transitions only ("shore", terrain_blend 2 or 1)
        LookNet,    ///< passes of the look package, color and light net ("look_net")
        HdWorld,    ///< HD graphics in the game world ("hd_world")
        HdUi,       ///< HD graphics in the user interface ("hd_ui")
        Lava,       ///< lava shader ("lava")
        Swamp,      ///< swamp of the greenland as water, off: the original swamp ("swamp", water_swamp 0)
        Toxic,      ///< bubbles and gas fountains on the mud of the wasteland ("toxic", water_toxic)
        Deco,       ///< ground decoration: grass, flowers, pebbles, cracks ("deco")
        Roads,      ///< soft roads: rounded bends, soft edges, procedural material ("roads")
        Detail,     ///< fine detail of the ground in the terrain surface ("detail", terrain_detail 0 <-> its level)
        Snow,       ///< look of the snow in the terrain surface ("snow", snow 0 <-> its level)
        Smoke,      ///< rendered smoke of the working buildings ("smoke", smoke_render 0 <-> its level)
        Fire,       ///< rendered fire of the burning buildings ("fire", fire_render 0 <-> its level)
        OverlayFont ///< font of the texts over the buildings, off: original font ("overlay_font", needs overlay_font
                    ///< folder)
    };

    /// Name in the settings (feature_key_target)
    const char* getFeatureName(Feature feature);
    /// Feature from its name in the settings, nothing if unknown
    std::optional<Feature> parseFeatureName(const std::string& name);

    /// Action of a key in game with these settings. If several actions have the same key, the first one of all, HD,
    /// shaders, feature is taken. The shader and feature keys have an action only with the developer menu (devMenu).
    Action getAction(const KeyEvent& ke, const GraphicsModSettings& settings);

    /// Window the HD key opens and closes: the console (iwGraphicsModConsole), with the developer menu (setting
    /// dev_menu) that menu (iwGraphicsMod)
    enum class KeyWindow
    {
        None,
        Console,
        DeveloperMenu
    };
    /// Window this key opens and closes, none for another key. Like the other keys only while the mod has something to
    /// switch (available).
    KeyWindow getWindowOfHdKey(const KeyEvent& ke, const GraphicsModSettings& settings, bool available);

    /// Handle a key in game: switch and return the text of the notice (graphicsMod::switchNotice). Empty if the key is
    /// not one of the mod or there is nothing to switch for it (also without graphics, graphicsMod::withoutGraphics):
    /// then the key goes on to the game as without the mod.
    std::string onKey(const KeyEvent& ke, const GraphicsModSettings& settings);

    /// The all key in the main menu: while the theme of the interface is off it turns it on (setting ui_theme, not
    /// saved) and shows it. Returns false for another key, while the theme is on and without graphics, then the key
    /// acts as onKey.
    bool turnsInterfaceOn(const KeyEvent& ke, GraphicsModSettings& settings);

    /// Number of changes of the look by the all key so far (onKey and turnsInterfaceOn): the fade of the key
    /// (graphicsMod::lookFade) tells whether a key changed something
    unsigned getNumLookChanges();

}} // namespace graphicsMod::modKeys
