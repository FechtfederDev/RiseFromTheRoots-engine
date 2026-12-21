// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <optional>
#include <string>
#include <vector>

/// Several HD packages in one folder (--hd <dir>): the folder is a single package if it has a description hd.json,
/// else every direct sub folder with one is a package. One texture pack is loaded at a time, another one can replace it
/// in the running game. A graphic the active texture pack has no HD version of is drawn as the original, never from
/// another texture pack. Graphics made for the game instead of scaled up from the original (field "ebene" =
/// "eigenbau": models, plants, animals) form a package of their own that is no texture pack: it is loaded with every
/// texture pack and takes precedence over it (hdAssets::load with both). The ground textures of a package (block
/// "boden", graphicsMod::hdGround) are chosen apart from it: any package with ground textures, or none for the original
/// ground. A package with ground textures only is not one to choose the graphics from. Display only: nothing here
/// touches game state, savegames, replays or network.
namespace hdAssets {

/// Id of the package chosen when no valid one is wanted
constexpr const char* DEFAULT_PACKAGE_ID = "oshd";
/// Id of the package of crafted graphics loaded if there are several
constexpr const char* DEFAULT_CRAFTED_PACKAGE_ID = "eigenbau";
/// Id of the package the ground textures are from without a choice: the ground of the new look
constexpr const char* DEFAULT_GROUND_PACKAGE_ID = "rfrboden";
/// Choice of the ground for the original ground
constexpr const char* ORIGINAL_GROUND_ID = "original";

struct PackageInfo
{
    /// Stable id (field "id" of the description, else the name of the folder)
    std::string id;
    /// Name shown (field "titel", else the id)
    std::string title;
    /// Field "experimentell" without "freigegeben" (released): only shown, the package is loaded like any other
    bool isExperimental = false;
    /// Field "ebene" = "eigenbau": crafted graphics, loaded with every texture pack (chooseCraftedPackage)
    bool isCrafted = false;
    /// Field "wandlicht_prozent" (0..100): strength of the wall light of this graphics set in percent (the default of
    /// the menu, graphicsMod wall_light_percent), 100 without the field
    int wallLightPercent = 100;
    std::string dir;
    unsigned numEntries = 0;
    /// Elements of the block "boden": ground textures
    unsigned numGroundTextures = 0;
};

/// True for a package to choose the graphics from: it is not crafted and has graphics or no ground textures
bool isTexturePack(const PackageInfo& package);
/// True for a package to choose the ground textures from
bool hasGround(const PackageInfo& package);

/// Packages of the folder sorted by id, empty if it has none. A package whose description cannot be read and a second
/// package with the same id are left out (with a log line).
std::vector<PackageInfo> findPackages(const std::string& dir);
/// Index of the texture pack with the wanted id, else of DEFAULT_PACKAGE_ID, else of the first one that is not
/// experimental, else of the first one; nullopt without packages. Without texture packs the same among all packages,
/// so the HD key still shows and hides the ground textures.
std::optional<unsigned> choosePackage(const std::vector<PackageInfo>& packages, const std::string& wantedId);
/// Index of the crafted package to load with the texture pack: the one with DEFAULT_CRAFTED_PACKAGE_ID, else the first
/// one; nullopt without crafted packages
std::optional<unsigned> chooseCraftedPackage(const std::vector<PackageInfo>& packages);

/// Find the packages of the folder, load the chosen one (choosePackage) with the crafted one (chooseCraftedPackage)
/// and choose the ground package with the id wantedGroundId: DEFAULT_GROUND_PACKAGE_ID if the folder has it for an
/// empty or unknown id (e.g. a package that was renamed or removed), none for ORIGINAL_GROUND_ID or without the default
/// one. Returns false if the folder has no package
/// or the chosen ones cannot be loaded; then the ground is the original one. isTexturePackNeeded: the same without a
/// texture pack (isTexturePack), neither the crafted package nor ground textures are shown alone.
bool loadPackages(const std::string& dir, const std::string& wantedId, const std::string& wantedGroundId = "",
                  bool isTexturePackNeeded = false);
/// Packages found by the last loadPackages
const std::vector<PackageInfo>& getPackages();
/// Folder given to the last loadPackages, empty before
const std::string& getFolder();
/// Packages of getPackages to choose the graphics from (choosePackage)
std::vector<const PackageInfo*> getTexturePacks();
/// Packages of getPackages with ground textures
std::vector<const PackageInfo*> getGroundPackages();
/// Texture pack loaded now, nullptr without one
const PackageInfo* getActivePackage();
/// Crafted package loaded now, nullptr without one
const PackageInfo* getCraftedPackage();
/// Load the texture pack with this id instead of the active one (with the crafted package) and create its textures
/// (repeatPreload). HD stays shown
/// or hidden as before. Returns false and keeps the active package for an unknown id or a package that cannot be
/// loaded.
bool selectPackage(const std::string& id);
/// Draw the ground with the textures of the package with this id, empty id: the original ground. Returns false and
/// keeps the choice for an id that is no package with ground textures. The textures are loaded when the ground is
/// drawn.
bool selectGroundPackage(const std::string& id);
/// Package chosen for the ground, nullptr: the original ground
const PackageInfo* getGroundPackage();

} // namespace hdAssets
