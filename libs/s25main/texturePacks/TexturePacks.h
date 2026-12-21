// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <boost/filesystem/path.hpp>
#include <array>
#include <optional>
#include <string>
#include <vector>

class glArchivItem_Bitmap;
class ResourceId;

/// Texture packs: a folder textures/<name> with files in the format of the original game for some of the landscapes.
/// While a pack is active the terrain is cut from its atlases and the entries of its archive replace those of the map
/// graphics one by one, what it does not have stays original. The palette animations of water and lava stay those of
/// the original file and run over the colors of the pack. A landscape the pack has no file for stays original. A pack
/// that cannot be read never becomes active. Display only: nothing here touches game state, savegames, replays or
/// network.
namespace texturePacks {

/// Landscapes a pack can have files for: greenland, wasteland, winter
constexpr unsigned NUM_LANDSCAPES = 3;
/// Stands for the files of the original game wherever a pack is chosen by name, so no folder can be a pack of that name
constexpr const char* ORIGINAL_NAME = "original";

enum class FileKind
{
    /// Image with the terrain, its edges and the roads (TEX5, TEX6, TEX7)
    Atlas,
    /// Archive with the objects of the map (MAP_0_Z, MAP_1_Z, MAP_2_Z)
    Objects
};

struct PackFile
{
    FileKind kind;
    unsigned landscape;
};

struct Pack
{
    /// Name of the folder
    std::string name;
    boost::filesystem::path dir;
    /// The folder has the description of an HD package: not a pack of this kind, it cannot be activated
    bool isHd = false;
    /// Files by landscape, empty: the pack has none for it
    std::array<boost::filesystem::path, NUM_LANDSCAPES> atlases;
    std::array<boost::filesystem::path, NUM_LANDSCAPES> objects;
};

/// True if the pack has files for the landscape
bool hasLandscape(const Pack& pack, unsigned landscape);
/// True if the pack has files for any landscape
bool hasFiles(const Pack& pack);

/// Meaning of a file in a pack, nullopt for a file to ignore. Case does not matter, a name in brackets may precede the
/// extension: TEX5(Tropical).LBM, tex7.lbm, MAP_2_Z(x).lst
std::optional<PackFile> parseFileName(const std::string& fileName);

/// Folders with the packs, the ones of the user first
std::vector<boost::filesystem::path> getDefaultRoots();
/// Packs in the folders sorted by name. Of packs with the same name the one in the first folder counts. A missing
/// folder has no packs and a folder called like ORIGINAL_NAME (in any case) is left out with a log line. The files are
/// not read.
std::vector<Pack> findPacks(const std::vector<boost::filesystem::path>& roots);

/// Read the files of the pack and tell if they can be used, nothing becomes active. Returns false with a log line if
/// not.
bool canRead(const Pack& pack);
/// Read the files of the pack and make it the active one. Returns false (with a log line) and changes nothing if a
/// file cannot be read or an atlas does not have the format of the original.
bool activate(const Pack& pack);
/// Back to the original files
void deactivate();
/// The active pack, nullptr: the original files
const Pack* getActive();
/// Bring the map graphics of the loader in line with the active pack and the landscape of the game. Call in the GL
/// context. Returns true if they changed.
bool syncObjects();
/// Bring back the map graphics of the original files until the next call of syncObjects. Call in the GL context.
void hideObjects();

/// Image to cut the textures of this atlas from: the one of the active pack if it has one, else the original
glArchivItem_Bitmap& getAtlas(const ResourceId& atlas, glArchivItem_Bitmap& original);

} // namespace texturePacks
