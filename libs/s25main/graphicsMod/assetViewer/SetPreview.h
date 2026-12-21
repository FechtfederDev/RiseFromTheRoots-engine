// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Rect.h"
#include "graphicsMod/assetViewer/AssetIndex.h"
#include "graphicsMod/assetViewer/AssetPictures.h"
#include "graphicsMod/assetViewer/PackContents.h"
#include "texturePacks/TexturePacks.h"
#include <array>
#include <future>
#include <optional>
#include <string>
#include <utility>
#include <vector>

class glArchivItem_BitmapBase;
struct WorldDescription;
namespace hdAssets {
struct PackageInfo;
}

/// Preview of the graphics on the page of the graphics of the workshop: a few buildings of the catalog in the version
/// of the chosen graphics set, the original crossed out where it has none, and the textures of the terrain each
/// landscape shows (of its texture pack, of the original files or the HD ground textures of the new look). Display
/// only.
namespace graphicsMod::assetViewer {

class SetPreview
{
public:
    /// Groups of the catalog shown, in their order: well known buildings, each of another people, as the sets differ
    /// most in the buildings
    static constexpr std::array<const char*, 5> GROUPS = {
      "gebaeude/Romans/sommer/Sawmill/fertig", "gebaeude/Vikings/sommer/Headquarters/fertig",
      "gebaeude/Japanese/sommer/Fortress/fertig", "gebaeude/Africans/sommer/Farm/fertig",
      "gebaeude/Babylonians/sommer/Mill/fertig"};

    /// The catalog of the folder of the HD packages, nothing shown without it
    explicit SetPreview(const std::string& hdFolder);
    ~SetPreview();
    SetPreview(const SetPreview&) = delete;
    SetPreview& operator=(const SetPreview&) = delete;

    /// Show the graphics of the package (with the crafted graphics before it, as in the game), the originals for
    /// nullptr
    void showSet(const hdAssets::PackageInfo* package, const hdAssets::PackageInfo* crafted);
    /// Show the terrain of each landscape: the texture pack of this name, the original textures for the original files
    /// (texturePacks::ORIGINAL_NAME) and a pack that is gone; an empty name is the new look: the HD ground textures of
    /// the package in the folder groundDir where it has one for the terrain (block "boden" of graphicsMod::hdGround),
    /// else the original texture, groundDir empty for none. Reads the files only when the names or the folder differ
    /// from those shown.
    void showLandscapes(const WorldDescription& world,
                        const std::array<std::string, texturePacks::NUM_LANDSCAPES>& packNames,
                        const std::string& groundDir);
    /// Start reading the HD ground textures of the package in the folder groundDir for showLandscapes, in the
    /// background: a preview shows them at once if they are read when it is made
    static void prefetchGround(const std::string& groundDir);
    /// Wait until the HD ground textures of showLandscapes are read. Without it the preview draws the original texture
    /// of a terrain until its HD texture is read in the background.
    void finishLoading();
    /// Id of the package shown (empty for the originals), nothing before showSet
    const std::optional<std::string>& getShownSet() const { return shownSet_; }

    /// Whether the set (with the crafted graphics) has no version of the graphic of the slot: then its original is
    /// crossed out
    bool isMissing(unsigned slot) const;
    /// Draw the graphic of the slot into the bounds
    void drawGraphic(unsigned slot, const Rect& bounds, unsigned missingColor);
    /// Number of textures of the terrain of the landscape
    unsigned getNumTextures(unsigned landscape) const;
    /// Number of them that are HD ground textures
    unsigned getNumHdTextures(unsigned landscape) const;
    /// Draw the textures of the landscape side by side into the bounds, each a square of the height of the bounds, a
    /// diamond on a neutral ground
    void drawTerrain(unsigned landscape, const Rect& bounds);

private:
    struct Slot
    {
        const Group* group = nullptr;
        HdPicture version;
        bool isMissing = true;
    };
    /// A texture of the terrain: of the atlas, else its HD ground texture
    struct Terrain
    {
        PackImage atlas;
        HdPicture hd;
        /// File of the HD texture and its pixels while they are read
        std::string hdFile;
        std::shared_future<GroundPixels> reading;
    };
    /// Take the HD texture of the terrain once it is read, wait for it if wanted
    static void takeGround(Terrain& terrain, bool wait);

    Pictures pictures_;
    std::optional<Catalog> catalog_;
    std::optional<PackageImages> images_, craftedImages_;
    std::array<Slot, GROUPS.size()> slots_;
    std::array<std::vector<Terrain>, texturePacks::NUM_LANDSCAPES> terrain_;
    std::optional<std::string> shownSet_;
    std::optional<std::pair<std::array<std::string, texturePacks::NUM_LANDSCAPES>, std::string>> shownLandscapes_;
};

} // namespace graphicsMod::assetViewer
