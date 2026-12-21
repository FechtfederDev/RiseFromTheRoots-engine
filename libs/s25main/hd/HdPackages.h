// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <optional>
#include <string>
#include <vector>

/// Several HD packages in one folder (--hd <dir>): the folder is a single package if it has a description hd.json,
/// else every direct sub folder with one is a package. One package is loaded at a time (hdAssets::load), another one
/// can replace it in the running game. A graphic the active package has no HD version of is drawn as the original,
/// never from another package. Display only: nothing here touches game state, savegames, replays or network.
namespace hdAssets {

/// Id of the package chosen when no valid one is wanted
constexpr const char* DEFAULT_PACKAGE_ID = "oshd";

struct PackageInfo
{
    /// Stable id (field "id" of the description, else the name of the folder)
    std::string id;
    /// Name shown (field "titel", else the id)
    std::string title;
    /// Field "experimentell": only shown, the package is loaded like any other
    bool isExperimental = false;
    std::string dir;
    unsigned numEntries = 0;
};

/// Packages of the folder sorted by id, empty if it has none. A package whose description cannot be read and a second
/// package with the same id are left out (with a log line).
std::vector<PackageInfo> findPackages(const std::string& dir);
/// Index of the package with the wanted id, else of DEFAULT_PACKAGE_ID, else of the first package that is not
/// experimental, else of the first one; nullopt without packages
std::optional<unsigned> choosePackage(const std::vector<PackageInfo>& packages, const std::string& wantedId);

/// Find the packages of the folder and load the chosen one (choosePackage). Returns false if the folder has no package
/// or the chosen one cannot be loaded.
bool loadPackages(const std::string& dir, const std::string& wantedId);
/// Packages found by the last loadPackages
const std::vector<PackageInfo>& getPackages();
/// Package loaded now, nullptr without one
const PackageInfo* getActivePackage();
/// Load the package with this id instead of the active one and create its textures (repeatPreload). HD stays shown or
/// hidden as before. Returns false and keeps the active package for an unknown id or a package that cannot be loaded.
bool selectPackage(const std::string& id);
/// Id of the package after the active one in the order of the ids (the first one after the last), empty without
/// packages
std::string getNextPackageId();

} // namespace hdAssets
