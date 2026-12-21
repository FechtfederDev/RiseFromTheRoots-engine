// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Desktop.h"
#include "graphicsMod/assetViewer/AssetPictures.h"
#include "graphicsMod/assetViewer/PackContents.h"
#include "texturePacks/TexturePacks.h"
#include <optional>
#include <vector>

class glArchivItem_BitmapBase;

/// Page "Texture packs" of the workshop of the graphics mod: the classic texture packs found in the folders of the game
/// and of the user (texturePacks) with what each says of its origin, author and license, the graphics it has by
/// landscape (textures of the terrain, edges and roads, trees, granite, other objects) and for each the original beside
/// the version of the pack; one the pack does not have is marked as not in the pack. The overview of a landscape shows
/// all textures of its terrain at once, a rectangle tiled, a diamond once, with the folder of the pack. Only reads the
/// files of the packs and of the game, nothing is copied or changed. Offered while the theme of the interface is.
class dskTexturePackViewer : public Desktop
{
public:
    dskTexturePackViewer();
    ~dskTexturePackViewer() override;

    /// The page is offered: the theme of the interface is active
    static bool isOffered();

protected:
    void drawImpl() override;

private:
    void msgButtonClick(unsigned ctrl_id) override;
    void msgComboSelectItem(unsigned ctrl_id, unsigned selection) override;
    void msgTableSelectItem(unsigned ctrl_id, const std::optional<unsigned>& selection) override;

    Rect getPictureRect(unsigned frameId) const;
    /// The textures of the terrain of the section side by side in rows, the chosen one framed
    void drawOverview();
    void showPack(unsigned index);
    void fillEntries();
    /// The pictures of the chosen entry or the overview
    void showView();
    void showImage();

    std::vector<texturePacks::Pack> packs_;
    std::vector<graphicsMod::assetViewer::PackSection> sections_;
    /// A choice of the content: a section of the pack, the textures of the terrain also as an overview
    struct ContentChoice
    {
        unsigned section;
        bool isOverview;
    };
    std::vector<ContentChoice> choices_;
    bool isOverview_ = false;
    const graphicsMod::assetViewer::PackSection* section_ = nullptr;
    const graphicsMod::assetViewer::PackEntry* entry_ = nullptr;
    unsigned imageIdx_ = 0;
    graphicsMod::assetViewer::Pictures pictures_;
    glArchivItem_BitmapBase* original_ = nullptr;
    glArchivItem_BitmapBase* inPack_ = nullptr;
};
