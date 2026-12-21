// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <vector>

struct GraphicsModSettings;
namespace hdAssets {
struct PackageInfo;
}

/// What the landscape is drawn from, one choice of the menu: the original files, the ground textures of an HD package
/// (hdAssets::selectGroundPackage) or a texture pack (texturePacks). A texture pack is shown like the original game:
/// while one is chosen the new look (HD graphics, ground textures, look with its shaders, overlay font) is held back.
/// That is derived from the choice: the switches and settings of the new look keep their values and all of it is back
/// as soon as the pack is no longer chosen. The all key then switches between the pack and the original files. Display
/// only: nothing here touches game state, savegames, replays or network.
namespace graphicsMod::landscapeChoice {

struct Entry
{
    /// The HD package with the ground textures
    const hdAssets::PackageInfo* groundPackage = nullptr;
    /// Name of the texture pack
    std::string packName;
    /// Neither of them: the original files
    bool isOriginal() const { return !groundPackage && packName.empty(); }
};

/// Look for texture packs again, the folders can change while the game runs
void findPacks();
/// The original files, the HD packages with ground textures, the texture packs (not the HD packages among them)
std::vector<Entry> getEntries();
/// Index in the entries of what is shown when the new look is on. A pack that failed is not shown.
unsigned getCurrent(const std::vector<Entry>& entries, const GraphicsModSettings& settings);
/// Make the entry the choice in the settings (not saved). Returns false and keeps the choice for a pack that cannot
/// be read, its name is then getFailedPack.
bool select(const Entry& entry, GraphicsModSettings& settings);
/// Choose the HD package with the graphics of the buildings and the world. Returns false if it cannot be read.
bool selectHdPackage(const std::string& id);
/// Bring the active texture pack, its objects and the new look in line with the choice and the all key. Needs the GL
/// context. Returns true if the textures cut from the atlases have to be made again. Call before the terrain is drawn.
bool sync(const GraphicsModSettings& settings);
/// The game ends: outside of a game nothing is held back
void leaveGame();
/// True if a texture pack is chosen that did not fail. The new look is held back then.
bool isPackChosen(const GraphicsModSettings& settings);
/// All key while a pack is chosen: switch between the pack and the original files. Returns true if the pack shows now.
bool togglePack(const GraphicsModSettings& settings);
/// Name of the pack that could not be read on the last try, empty if there is none
const std::string& getFailedPack();

} // namespace graphicsMod::landscapeChoice
