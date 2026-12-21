// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Rect.h"
#include "graphicsMod/assetViewer/AssetIndex.h"
#include <optional>
#include <string>
#include <vector>

struct WorldDescription;
namespace texturePacks {
struct Pack;
}

/// What a texture pack (texturePacks) has beside the original files, for the page "Texture packs" of the workshop: the
/// textures of the terrain, its edges and roads cut from the atlases and the objects of the map (trees, granite and the
/// others) by landscape. Only reads the files of the pack and of the game. Display only.
namespace graphicsMod::assetViewer {

class Pictures;

/// One image beside its original: an image of an archive, of an atlas only the part of the texture
struct PackImage
{
    ImageId original;
    /// The image in the pack, nothing if the pack does not have it
    std::optional<ImageId> inPack;
    /// Part of the atlas with the texture, nothing for a whole image
    std::optional<Rect> part;
    /// The texture of the terrain is only the diamond between the middles of the edges of the part (water, lava), the
    /// corners of the part belong to no texture
    bool isDiamond = false;
};

/// A row of the list: a terrain, an edge, a road, a tree with its frames and shadows, a granite with its sizes, another
/// object
struct PackEntry
{
    std::string name;
    std::vector<PackImage> images;
    /// The pack has at least one of the images
    bool isInPack() const;
};

enum class PackSectionKind
{
    Terrain,
    EdgesAndRoads,
    Trees,
    Granite,
    OtherObjects
};

struct PackSection
{
    /// Landscape of texturePacks (0 greenland, 1 wasteland, 2 winter)
    unsigned landscape;
    PackSectionKind kind;
    std::vector<PackEntry> entries;
};

/// What the pack says of itself, each part empty if it says nothing
struct PackInfo
{
    std::string origin;
    std::string author;
    std::string license;
};

/// The sections of the landscapes the pack has files for, in the order of the landscapes and of PackSectionKind: the
/// textures of an atlas of the pack, the objects of its archive. Sections without entries are left out. The pictures
/// read the archives of the pack and of the game.
std::vector<PackSection> listContents(const texturePacks::Pack& pack, const WorldDescription& world,
                                      Pictures& pictures);
/// The terrains of the landscape in the order of the description of the world, each with its texture: the part of the
/// original atlas, in the atlas of the pack if it has one for the landscape
std::vector<PackEntry> listTerrain(const texturePacks::Pack& pack, const WorldDescription& world, unsigned landscape);
/// Draw a texture of an atlas into the bounds, of the pack if it has it: a rectangle as tiles x tiles squares
/// (drawTiled), a diamond once on a neutral ground filling the bounds
void drawTexture(Pictures& pictures, const PackImage& texture, const Rect& bounds, unsigned tiles);
/// Origin, author and license from a text file of the pack (readme, info or license, lines "Author: ...",
/// "License: ...", "Source: ..." or "Origin: ..."), the origin else from a folder name "<name>_by_<origin>"
PackInfo readInfo(const texturePacks::Pack& pack);

} // namespace graphicsMod::assetViewer
