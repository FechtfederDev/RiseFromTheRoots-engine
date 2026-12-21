// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Register.h"
#include "driver/KeyEvent.h"
#include <array>
#include <string>
#include <utility>
#include <vector>

namespace libsiedler2 {
class ArchivItem_Ini;
} // namespace libsiedler2

/// Settings of the graphics mod: the saved value of every switch of the register (graphicsMod::reg, loaded and saved
/// from its table), the packages and the keys to switch between new and original look. Stored in their own section of
/// the settings file, which clients without the mod ignore.
struct GraphicsModSettings
{
    static constexpr const char* SECTION_NAME = "graphics_mod";
    /// Keys of the graphics set chosen for each landscape, in the order of the landscapes
    static constexpr std::array TEXTURE_PACK_KEYS = {"texture_pack_green", "texture_pack_waste", "texture_pack_winter"};
    static constexpr unsigned NUM_TEXTURE_PACK_KEYS = TEXTURE_PACK_KEYS.size();

    /// HD package folder loaded at start: one package (hd.json) or one in each sub folder (hdAssets::loadPackages),
    /// empty: none. The command line option --hd takes precedence.
    std::string hdPackage;
    /// Id of the HD package chosen in the menu (hdAssets::selectPackage), empty: the default package
    std::string hdPackageId;
    /// Id of the HD package the ground textures are from (hdAssets::loadPackages): empty for the ground of the new look
    /// (hdAssets::DEFAULT_GROUND_PACKAGE_ID), hdAssets::ORIGINAL_GROUND_ID for the original ground
    std::string hdGroundPackageId;
    /// Graphics set chosen for each landscape (greenland, wasteland, winter; graphicsMod::landscapeChoice): the name of
    /// a texture pack, "original" or empty for the HD package hdPackageId
    std::array<std::string, NUM_TEXTURE_PACK_KEYS> texturePacks;
    /// The choices of the landscapes apply (graphicsMod::landscapeChoice::getChoice), off: every landscape shows the
    /// HD package and the choices stay saved for the next time it is on
    bool isTexturePackOn = false;
    /// Look package folder (look.json) loaded at start, empty: none. The command line option --look takes precedence.
    std::string lookPackage;
    /// Font folder (overlay_font.txt and its atlases) for the texts over the buildings, empty: original font. The
    /// command line option --overlay-font takes precedence.
    std::string overlayFont;
    /// Calibration of the wall light (graphicsMod::wallLight::setK), -100..100, no switch of the menu
    int wallLightK = 0;
    /// Keys of the graphics mod in game (graphicsMod::modKeys). Allowed are F1, F4, F5 and F6, F7 (the latter only used
    /// by the cheat mode of RttR, the mod keys take them while the mod is active), KeyType::Invalid: no key.
    /// Key switching all effects together (HD graphics and shaders)
    KeyType allKey = KeyType::F5;
    /// Key opening the console of the mod, with dev_menu the developer menu
    KeyType hdKey = KeyType::F6;
    /// Key switching the shaders (world look with water, terrain and coast), only with devMenu
    KeyType shaderKey = KeyType::F7;
    /// Key switching a single feature, see featureKeyTarget, only with devMenu
    KeyType featureKey = KeyType::F4;
    /// Feature switched by featureKey, name as in graphicsMod::modKeys::getFeatureName ("shore", "terrain"...).
    /// Unknown names: the key does nothing.
    std::string featureKeyTarget = "shore";
    /// Developer menu of the graphics mod (iwGraphicsMod: the single switches are for development only): the HD
    /// key opens and closes a window with all switches of graphicsMod::switches instead of the console, and the shader
    /// and feature keys switch their parts of the new look. Off (default): the HD key opens the console, the shader
    /// and feature keys go on to the game.
    bool devMenu = false;
    /// The switches are still those of the original because no start with a package of the mod has set them: the next
    /// one gives the recommended look (newLook::applyAtStart). Loading settings without a switch sets it, as the game
    /// saves new settings before it knows its packages. In the settings file only while true.
    bool isRecommendedLookDue = false;

    /// Saved value of a switch of the register (its default if not set); a switch of the running game only has none
    int get(graphicsMod::reg::Key key) const { return values_[static_cast<unsigned>(key)]; }
    /// Sets the saved value, clamped to the stages of the switch
    void set(graphicsMod::reg::Key key, int value)
    {
        values_[static_cast<unsigned>(key)] = graphicsMod::reg::entry(key).clamp(value);
    }

    /// Read from the section, missing values keep their defaults. Section may be nullptr (missing)
    void load(const libsiedler2::ArchivItem_Ini* section);
    /// The loaded section had a switch of the register: false for a first start (packages and keys only, no section)
    bool hasSavedSwitches() const { return hasSavedSwitches_; }
    void save(libsiedler2::ArchivItem_Ini& section) const;
    /// Keys of the section that are no switches of the register (packages, keys) with their default as saved
    static std::vector<std::pair<std::string, std::string>> getOtherDefaults();

    /// Name of the key in the settings file ("F4", "none")
    static std::string getKeyName(KeyType key);
    /// Key from its name in the settings file, KeyType::Invalid for "none", unknown and used keys
    static KeyType parseKeyName(const std::string& name);

private:
    static std::array<int, graphicsMod::reg::NUM_KEYS> getDefaults();
    std::array<int, graphicsMod::reg::NUM_KEYS> values_ = getDefaults();
    bool hasSavedSwitches_ = false;
};
