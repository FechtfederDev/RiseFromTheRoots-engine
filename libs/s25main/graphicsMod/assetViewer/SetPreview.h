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
#include <optional>
#include <string>
#include <vector>

class glArchivItem_BitmapBase;
struct WorldDescription;
namespace hdAssets {
struct PackageInfo;
}

/// Preview of the graphics on the page of the graphics of the workshop: a few buildings of the catalog in the version
/// of the chosen graphics set, the original crossed out where it has none, and the textures of the terrain each
/// landscape shows (of its texture pack, else of the original files). Display only.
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
    /// Show the terrain of each landscape: the texture pack of this name, else (empty or the original files) the
    /// original textures
    void showLandscapes(const WorldDescription& world,
                        const std::array<std::string, texturePacks::NUM_LANDSCAPES>& packNames);
    /// Id of the package shown (empty for the originals), nothing before showSet
    const std::optional<std::string>& getShownSet() const { return shownSet_; }
    /// Names of the packs shown, nothing before showLandscapes
    const std::optional<std::array<std::string, texturePacks::NUM_LANDSCAPES>>& getShownLandscapes() const
    {
        return shownLandscapes_;
    }

    /// Whether the set (with the crafted graphics) has no version of the graphic of the slot: then its original is
    /// crossed out
    bool isMissing(unsigned slot) const;
    /// Draw the graphic of the slot into the bounds
    void drawGraphic(unsigned slot, const Rect& bounds, unsigned missingColor);
    /// Number of textures of the terrain of the landscape
    unsigned getNumTextures(unsigned landscape) const;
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

    Pictures pictures_;
    std::optional<Catalog> catalog_;
    std::optional<PackageImages> images_, craftedImages_;
    std::array<Slot, GROUPS.size()> slots_;
    std::array<std::vector<PackImage>, texturePacks::NUM_LANDSCAPES> terrain_;
    std::optional<std::string> shownSet_;
    std::optional<std::array<std::string, texturePacks::NUM_LANDSCAPES>> shownLandscapes_;
};

} // namespace graphicsMod::assetViewer
