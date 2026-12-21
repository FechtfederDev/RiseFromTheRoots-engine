// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Desktop.h"
#include "graphicsMod/assetViewer/AssetIndex.h"
#include "graphicsMod/assetViewer/AssetPictures.h"
#include <optional>
#include <string>
#include <vector>

namespace hdAssets {
struct PackageInfo;
}

/// Page "Asset viewer" of the workshop of the graphics mod: lists the graphics of the catalog by category and people,
/// marks for a chosen HD package which of them it has (converted, crafted, missing) and shows the original beside the
/// version of the package with what is known of how it was made (model, prompt, seed, method). Only shows files,
/// nothing is made or changed. Offered while the theme of the interface is.
class dskAssetViewer : public Desktop
{
public:
    dskAssetViewer();
    ~dskAssetViewer() override;

    /// The page is offered: the theme of the interface is active
    static bool isOffered();

protected:
    void drawImpl() override;

private:
    struct Package
    {
        const hdAssets::PackageInfo* info;
        /// Graphics of the package, nullopt if it has no list of them
        std::optional<graphicsMod::assetViewer::PackageImages> images;
    };

    void msgButtonClick(unsigned ctrl_id) override;
    void msgComboSelectItem(unsigned ctrl_id, unsigned selection) override;
    void msgTableSelectItem(unsigned ctrl_id, const std::optional<unsigned>& selection) override;

    /// Rectangle of a picture inside its frame (a control)
    Rect getPictureRect(unsigned frameId) const;
    /// The view of the chosen package, nullopt without one or without its list
    std::optional<graphicsMod::assetViewer::PackageView> getView() const;
    void fillPeople();
    void fillGroups();
    void showImage();

    std::optional<graphicsMod::assetViewer::Catalog> catalog_;
    std::vector<Package> packages_;
    /// Index in packages_ of the crafted package, shown with every other one
    std::optional<unsigned> craftedIdx_;
    std::optional<unsigned> packageIdx_;
    /// People of the entries of the combo box after "All"
    std::vector<std::string> people_;
    std::vector<const graphicsMod::assetViewer::Group*> groups_;
    const graphicsMod::assetViewer::Group* group_ = nullptr;
    unsigned imageIdx_ = 0;
    graphicsMod::assetViewer::Pictures pictures_;
    glArchivItem_BitmapBase* original_ = nullptr;
    graphicsMod::assetViewer::HdPicture hdPicture_;
};
