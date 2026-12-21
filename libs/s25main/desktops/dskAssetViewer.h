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
/// of the catalog by category and people, marks which of them the set has and which the game shows crafted (converted,
/// converted - RttF, missing - RttF, missing) and shows the original beside the version the game shows with what is
/// known of how it was made (model, prompt, seed, method); where the game shows a crafted version instead of that of
/// the set, the buttons of the images show both, a missing version is marked as not converted. At the top right it
/// counts the images of each category the set has and those that are crafted. A building of a people is one entry of
/// the list for both seasons, named as in the game; a click on it opens its winter and its other states (construction,
/// door) below it, the winter of a state only where it looks different, and closes those of another building; a click
/// on it again closes them. Only shows files, nothing is made or changed. A search keeps the entries whose name or that
/// of a part has its text. The keys left and right close and open the chosen building, left on a part goes to its
/// building. Offered while the theme of the interface is.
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
    void msgTableLeftButton(unsigned ctrl_id, const std::optional<unsigned>& selection) override;
    void msgEditChange(unsigned ctrl_id) override;
    bool msgKeyDown(const KeyEvent& ke) override;

    /// Rectangle of a picture inside its frame (a control)
    Rect getPictureRect(unsigned frameId) const;
    /// The sets in the order of the list of sets, then the packages it does not name
    void addSets();
    /// Texts of the coverage of each category of the catalog
    void addCoverage();
    /// Show what is known of the chosen set and its coverage
    void showSet();
    /// Coverage of each category by the chosen set, the chosen category marked
    void showCoverage();
    /// The next or previous image of the group, or version of it
    void browse(bool isForward);
    void fillPeople();
    void fillGroups();

    /// What a row of the list shows: an entry or one of its parts
    struct RowKey
    {
        unsigned entryIdx;
        std::optional<unsigned> partIdx;
    };
    RowKey getRowKey(unsigned row) const;
    std::optional<unsigned> findRow(const RowKey& key) const;
    std::optional<unsigned> findRow(const graphicsMod::assetViewer::Group& group) const;
    std::vector<std::string> makeRow(const RowKey& key) const;
    /// The parts of the open entry follow it directly
    bool isLaidOut() const;
    /// Show the parts of this entry below it (none for nullopt), the shown group stays selected
    void openEntry(const std::optional<unsigned>& entryIdx);
    void showImage();

    std::optional<graphicsMod::assetViewer::Catalog> catalog_;
    std::vector<Set> sets_;
    /// Index in sets_ of the crafted package, shown with every other package
    std::optional<unsigned> craftedIdx_;
    std::optional<unsigned> setIdx_;
    /// The view of the chosen set, nullopt without one or without its list
    std::optional<graphicsMod::assetViewer::PackageView> view_;
    /// Coverage of the categories by the chosen set
    std::vector<graphicsMod::assetViewer::Coverage> coverage_;
    /// People of the entries of the combo box after "All"
    std::vector<std::string> people_;
    std::vector<graphicsMod::assetViewer::ListEntry> entries_;
    /// Entry whose parts the list shows
    std::optional<unsigned> openEntryIdx_;
    /// The rows of the list are being changed, the selection of the table is no choice of the user
    bool isChangingRows_ = false;
    /// The last selection chose the group that was shown before
    bool isSelectedAgain_ = false;
    const graphicsMod::assetViewer::Group* group_ = nullptr;
    unsigned imageIdx_ = 0;
    /// The version of the set is shown instead of the crafted one the game shows
    bool isPackageImageShown_ = false;
    graphicsMod::assetViewer::Pictures pictures_;
    glArchivItem_BitmapBase* original_ = nullptr;
    graphicsMod::assetViewer::HdPicture hdPicture_;
    /// The chosen set has no version of the shown image
    bool isVersionMissing_ = false;
};
