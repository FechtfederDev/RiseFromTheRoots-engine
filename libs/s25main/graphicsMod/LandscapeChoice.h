// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <optional>
#include <string>
#include <vector>

struct GraphicsModSettings;
namespace hdAssets {
struct PackageInfo;
}

/// The graphics sets of the menu: the original files, the texture packs (texturePacks) and the HD packages. The HD
/// package applies to every landscape until the texture packs are on (GraphicsModSettings::isTexturePackOn), then
/// each landscape shows its choice: the original files or a texture pack, an empty choice counts as the original
/// files. Turning them off keeps the choices for the next time. A choice in the list of sets applies to all landscapes
/// the set has: an HD package has all of them (and turns the packs off), a texture pack those it has files for. A
/// texture pack and the original files are shown like the original game: while
/// one of them is chosen for the landscape of the game the new look (HD graphics, ground textures, look with its
/// shaders, overlay font) is held back. That is derived from the choice: the switches and settings of the new look keep
/// their values and all of it is back as soon as the set is an HD package again. The all key switches between a pack
/// and the original files. A chosen pack that is gone or has no files for the landscape counts as no choice: the HD
/// package applies and the choice stays saved. Display only: nothing here touches game state, savegames, replays or
/// network.
namespace graphicsMod::landscapeChoice {

struct Entry
{
    /// The HD package
    const hdAssets::PackageInfo* hdPackage = nullptr;
    /// Name of the texture pack
    std::string packName;
    /// Neither of them: the original files
    bool isOriginal() const { return !hdPackage && packName.empty(); }
};

/// Look for texture packs again, the folders can change while the game runs
void findPacks();
/// The original files, the texture packs for the landscape of the game, the HD packages. A pack without a file for any
/// landscape is damaged and stays in the list.
std::vector<Entry> getEntries();
/// Index in the entries of the set that applies to the landscape of the game
unsigned getCurrent(const std::vector<Entry>& entries, const GraphicsModSettings& settings);
/// Make the entry the choice in the settings (not saved). Returns false and keeps the choice for a set that cannot be
/// read, for a pack its name is then getFailedPack.
bool select(const Entry& entry, GraphicsModSettings& settings);
/// Make the texture pack the choice for its landscapes (not saved), like select. It need not have the landscape of the
/// game, then that one stays as it is.
bool selectPack(const std::string& name, GraphicsModSettings& settings);
/// Name of the landscape (0 greenland, 1 wasteland, 2 winter) in the language of the game
std::string getLandscapeName(unsigned landscape);
/// Names of the texture packs with files for the landscape (0 greenland, 1 wasteland, 2 winter), sorted by name
std::vector<std::string> getPacks(unsigned landscape);
/// The choice that applies to the landscape (0 greenland, 1 wasteland, 2 winter): empty for the HD package while the
/// texture packs are off, else the saved choice with ORIGINAL_NAME of texturePacks for an empty one
std::string getChoice(const GraphicsModSettings& settings, unsigned landscape);
/// Turn the texture packs on or off (not saved), the choices of the landscapes stay
void setTexturePackOn(bool isOn, GraphicsModSettings& settings);
/// Make the choice for one landscape (not saved): the name of a pack with files for it, ORIGINAL_NAME of texturePacks
/// or empty for the original files; it turns the texture packs on. Returns false and keeps the choice for a pack that
/// cannot be read, its name is then getFailedPack.
bool selectFor(unsigned landscape, const std::string& choice, GraphicsModSettings& settings);
/// All landscapes follow the chosen HD package again: the texture packs are off and the choices empty (not saved)
void useHdPackage(GraphicsModSettings& settings);
/// Choose the HD package with the graphics of the buildings and the world. Returns false if it cannot be read.
bool selectHdPackage(const std::string& id);
/// A game starts on this landscape, the choices of that landscape count until leaveGame
void enterGame(unsigned landscape);
/// Index of the landscape of the game, nullopt outside of a game and for a landscape packs cannot have files for
std::optional<unsigned> getLandscape();
/// Bring the active texture pack, its objects and the new look in line with the choice and the all key. Needs the GL
/// context. Returns true if the textures cut from the atlases have to be made again. Call before the terrain is drawn.
bool sync(const GraphicsModSettings& settings);
/// The game ends: outside of a game nothing is held back and the next game looks for the packs again
void leaveGame();
/// True if a texture pack applies to the landscape of the game that did not fail
bool isPackChosen(const GraphicsModSettings& settings);
/// True if the set of the landscape of the game holds the new look back: a texture pack or the original files
bool isHeldBack(const GraphicsModSettings& settings);
/// All key while a pack is chosen: switch between the pack and the original files. Returns true if the pack shows now.
bool togglePack(const GraphicsModSettings& settings);
/// Name of the pack that could not be read on the last try, empty if there is none
const std::string& getFailedPack();

/// The new look as far as the choice holds it back (isHeldBack): the HD graphics, the look with its shaders and the
/// overlay font. Defined by the adapter (SwitchHooks.cpp), which knows these parts, so the choice knows none.
struct LookHooks
{
    void (*setHeldBack)(bool heldBack);
};
const LookHooks& getLookHooks();

} // namespace graphicsMod::landscapeChoice
