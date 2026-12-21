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

/// Page "Asset viewer" of the workshop of the graphics mod. It offers the sets of HD graphics, each made by one model:
/// the HD packages and the sets only for viewing that the list of sets names. For the chosen set it lists the graphics
/// of the catalog by category and people, marks which of them the set has (converted, crafted, missing) and shows the
/// original beside the version of the set with what is known of how it was made (model, prompt, seed, method); a
/// missing version is marked as not converted. Only shows files, nothing is made or changed. Offered while the theme
/// of the interface is.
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
    struct Set
    {
        /// The package of the game, nullptr for a set only for viewing
        const hdAssets::PackageInfo* package;
        /// What the list of sets says of it, only the id and the title if it is not listed
        graphicsMod::assetViewer::SetInfo info;
        /// Graphics of the set, nullopt if it has no list of them
        std::optional<graphicsMod::assetViewer::PackageImages> images;
    };

    void msgButtonClick(unsigned ctrl_id) override;
    void msgComboSelectItem(unsigned ctrl_id, unsigned selection) override;
    void msgTableSelectItem(unsigned ctrl_id, const std::optional<unsigned>& selection) override;

    /// Rectangle of a picture inside its frame (a control)
    Rect getPictureRect(unsigned frameId) const;
    /// The sets in the order of the list of sets, then the packages it does not name
    void addSets();
    /// The view of the chosen set, nullopt without one or without its list
    std::optional<graphicsMod::assetViewer::PackageView> getView() const;
    void showSet();
    void fillPeople();
    void fillGroups();
    void showImage();

    std::optional<graphicsMod::assetViewer::Catalog> catalog_;
    std::vector<Set> sets_;
    /// Index in sets_ of the crafted package, shown with every other package
    std::optional<unsigned> craftedIdx_;
    std::optional<unsigned> setIdx_;
    /// People of the entries of the combo box after "All"
    std::vector<std::string> people_;
    std::vector<const graphicsMod::assetViewer::Group*> groups_;
    const graphicsMod::assetViewer::Group* group_ = nullptr;
    unsigned imageIdx_ = 0;
    graphicsMod::assetViewer::Pictures pictures_;
    glArchivItem_BitmapBase* original_ = nullptr;
    graphicsMod::assetViewer::HdPicture hdPicture_;
    /// The chosen set has no version of the shown image
    bool isVersionMissing_ = false;
};
