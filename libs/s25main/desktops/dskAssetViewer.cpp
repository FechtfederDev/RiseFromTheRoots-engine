// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "dskAssetViewer.h"
#include "Loader.h"
#include "WindowManager.h"
#include "controls/ctrlComboBox.h"
#include "controls/ctrlDeepening.h"
#include "controls/ctrlMultiline.h"
#include "controls/ctrlTable.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextDeepening.h"
#include "dskReturnToFuture.h"
#include "graphicsMod/ui/UiTheme.h"
#include "hd/HdPackages.h"
#include "helpers/containerUtils.h"
#include "helpers/format.hpp"
#include "ogl/FontStyle.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "s25util/colors.h"
#include <boost/filesystem/path.hpp>
#include <array>
#include <mygettext/mygettext.h>
#include <string>
#include <vector>

namespace av = graphicsMod::assetViewer;

namespace {
enum
{
    ID_txtTitle,
    ID_txtSet,
    ID_cbSet,
    ID_txtSetInfo,
    ID_txtCategory,
    ID_cbCategory,
    ID_txtPeople,
    ID_cbPeople,
    ID_tblGroups,
    ID_txtOriginal,
    ID_txtVersion,
    ID_dpOriginal,
    ID_dpVersion,
    ID_btPrevious,
    ID_txtImage,
    ID_btNext,
    ID_mlInfo,
    ID_btBack
};

/// Layout in the units of the menus (800 x 600): the choice of the set and what is known of it at the top, below the
/// list on the left, the two pictures and the information on the right
constexpr int LIST_LEFT = 20;
constexpr int LIST_WIDTH = 290;
constexpr int COMBO_LEFT = 110;
constexpr Extent COMBO_SIZE(200, 20);
/// The choice of the set is wider, its entries name the model
constexpr Extent SET_COMBO_SIZE(420, 20);
/// Height of the opened list of a combo box
constexpr unsigned short COMBO_LIST_HEIGHT = 200;
constexpr int SET_TOP = 70;
constexpr int ROW_HEIGHT = 26;
constexpr int ROW_TOP = SET_TOP + 2 * ROW_HEIGHT;
constexpr int TABLE_TOP = ROW_TOP + 2 * ROW_HEIGHT + 2;
constexpr int CONTENT_BOTTOM = 540;
constexpr int VIEW_LEFT = 330;
constexpr int VIEW_RIGHT = 780;
constexpr int PICTURE_GAP = 20;
constexpr int PICTURE_WIDTH = (VIEW_RIGHT - VIEW_LEFT - PICTURE_GAP) / 2;
constexpr int PICTURE_TOP = ROW_TOP + 16;
constexpr int PICTURE_HEIGHT = 200;
/// Free space between the frame of a picture and the picture
constexpr int PICTURE_INSET = 6;
constexpr int NAVIGATION_TOP = PICTURE_TOP + PICTURE_HEIGHT + 6;
constexpr Extent NAVIGATION_BUTTON_SIZE(30, 20);
constexpr int INFO_TOP = NAVIGATION_TOP + 28;
/// Column of the table with the index of the group in groups_ (hidden, the table may sort its rows)
constexpr unsigned GROUP_INDEX_COLUMN = 2;

const char* getStatusName(av::Status status)
{
    switch(status)
    {
        case av::Status::Converted: return gettext_noop("converted");
        case av::Status::Crafted: return gettext_noop("crafted");
        case av::Status::Partly: return gettext_noop("partly");
        case av::Status::Missing: return gettext_noop("missing");
    }
    return "";
}

/// Color of the mark of a version the chosen set does not have
constexpr unsigned MISSING_COLOR = 0xFFE05040;

/// What is known of the set in one line, empty if nothing
std::string describe(const av::SetInfo& set)
{
    const std::pair<const char*, const std::string*> parts[] = {{gettext_noop("Model: %1%"), &set.model},
                                                                {gettext_noop("License: %1%"), &set.license},
                                                                {gettext_noop("Needs: %1%"), &set.performance},
                                                                {gettext_noop("State: %1%"), &set.state}};
    std::string text;
    for(const auto& [format, part] : parts)
    {
        if(!part->empty())
            text += (text.empty() ? "" : " | ") + helpers::format(_(format), *part);
    }
    return text;
}

/// Id of the group without its category, which the list shows above it
std::string getGroupName(const av::Group& group)
{
    const std::string prefix = group.category + "/";
    return group.id.compare(0, prefix.size(), prefix) == 0 ? group.id.substr(prefix.size()) : group.id;
}

} // namespace

dskAssetViewer::dskAssetViewer() : Desktop(LOADER.getImageN("setup013", 0))
{
    addText(ID_txtTitle, DrawPoint(400, 10), _("Asset viewer"), COLOR_YELLOW, FontStyle::CENTER, LargeFont);

    struct Choice
    {
        unsigned labelId, comboId;
        const char* label;
    };
    addText(ID_txtSet, DrawPoint(LIST_LEFT, SET_TOP + 3), _("Asset set:"), COLOR_YELLOW, FontStyle{}, NormalFont);
    addComboBox(ID_cbSet, DrawPoint(COMBO_LEFT, SET_TOP), SET_COMBO_SIZE, TextureColor::Grey, NormalFont,
                COMBO_LIST_HEIGHT);
    addText(ID_txtSetInfo, DrawPoint(LIST_LEFT, SET_TOP + ROW_HEIGHT + 3), "", COLOR_WHITE, FontStyle{}, NormalFont);
    const std::array<Choice, 2> choices{{{ID_txtCategory, ID_cbCategory, gettext_noop("Category:")},
                                         {ID_txtPeople, ID_cbPeople, gettext_noop("People:")}}};
    int top = ROW_TOP;
    for(const Choice& choice : choices)
    {
        addText(choice.labelId, DrawPoint(LIST_LEFT, top + 3), _(choice.label), COLOR_YELLOW, FontStyle{}, NormalFont);
        addComboBox(choice.comboId, DrawPoint(COMBO_LEFT, top), COMBO_SIZE, TextureColor::Grey, NormalFont,
                    COMBO_LIST_HEIGHT);
        top += ROW_HEIGHT;
    }
    using SRT = ctrlTable::SortType;
    addTable(
      ID_tblGroups, DrawPoint(LIST_LEFT, TABLE_TOP), Extent(LIST_WIDTH, CONTENT_BOTTOM - TABLE_TOP), TextureColor::Grey,
      NormalFont,
      ctrlTable::Columns{{_("Graphic"), 190, SRT::String}, {_("Status"), 80, SRT::String}, {"", 0, SRT::Default}});

    const int versionLeft = VIEW_LEFT + PICTURE_WIDTH + PICTURE_GAP;
    addText(ID_txtOriginal, DrawPoint(VIEW_LEFT + PICTURE_WIDTH / 2, ROW_TOP), _("Original"), COLOR_YELLOW,
            FontStyle::CENTER, NormalFont);
    addText(ID_txtVersion, DrawPoint(versionLeft + PICTURE_WIDTH / 2, ROW_TOP), "", COLOR_YELLOW, FontStyle::CENTER,
            NormalFont);
    addTextDeepening(ID_dpOriginal, DrawPoint(VIEW_LEFT, PICTURE_TOP), Extent(PICTURE_WIDTH, PICTURE_HEIGHT),
                     TextureColor::Grey, "", NormalFont, COLOR_YELLOW);
    addTextDeepening(ID_dpVersion, DrawPoint(versionLeft, PICTURE_TOP), Extent(PICTURE_WIDTH, PICTURE_HEIGHT),
                     TextureColor::Grey, "", NormalFont, MISSING_COLOR);
    addTextButton(ID_btPrevious, DrawPoint(VIEW_LEFT, NAVIGATION_TOP), NAVIGATION_BUTTON_SIZE, TextureColor::Grey, "<",
                  NormalFont);
    addText(ID_txtImage, DrawPoint((VIEW_LEFT + VIEW_RIGHT) / 2, NAVIGATION_TOP + 3), "", COLOR_YELLOW,
            FontStyle::CENTER, NormalFont);
    addTextButton(ID_btNext, DrawPoint(VIEW_RIGHT - NAVIGATION_BUTTON_SIZE.x, NAVIGATION_TOP), NAVIGATION_BUTTON_SIZE,
                  TextureColor::Grey, ">", NormalFont);
    addMultiline(ID_mlInfo, DrawPoint(VIEW_LEFT, INFO_TOP), Extent(VIEW_RIGHT - VIEW_LEFT, CONTENT_BOTTOM - INFO_TOP),
                 TextureColor::Grey, NormalFont);
    addTextButton(ID_btBack, DrawPoint(300, 560), Extent(200, 22), TextureColor::Red1, _("Back"), NormalFont);

    const std::string& folder = hdAssets::getFolder();
    if(!folder.empty())
        catalog_ = av::readCatalog(boost::filesystem::path(folder) / av::CATALOG_FILE);
    addSets();

    auto* cbCategory = getCtrl<ctrlComboBox>(ID_cbCategory);
    if(catalog_)
    {
        for(const av::Category& category : catalog_->categories)
            cbCategory->addItem(_(category.title));
        if(!catalog_->categories.empty())
            cbCategory->setSelection(0);
    }
    fillPeople();
    showSet();
}

dskAssetViewer::~dskAssetViewer() = default;

void dskAssetViewer::addSets()
{
    const std::string& folder = hdAssets::getFolder();
    const std::vector<av::SetInfo> listed =
      folder.empty() ? std::vector<av::SetInfo>{} : av::readSets(boost::filesystem::path(folder) / av::SETS_FILE);
    std::vector<const hdAssets::PackageInfo*> packages;
    for(const hdAssets::PackageInfo& info : hdAssets::getPackages())
    {
        if(info.isCrafted || hdAssets::isTexturePack(info))
            packages.push_back(&info);
    }
    const auto findPackage = [&packages](const std::string& id) -> const hdAssets::PackageInfo* {
        const auto it = helpers::findIf(packages, [&id](const hdAssets::PackageInfo* info) { return info->id == id; });
        return it == packages.end() ? nullptr : *it;
    };
    for(const av::SetInfo& set : listed)
    {
        if(!set.folder.empty())
        {
            if(!findPackage(set.id))
                sets_.push_back(Set{nullptr, set, av::readPackageImages(boost::filesystem::path(folder) / set.folder)});
        } else if(const hdAssets::PackageInfo* package = findPackage(set.id))
            sets_.push_back(Set{package, set, av::readPackageImages(package->dir)});
    }
    for(const hdAssets::PackageInfo* package : packages)
    {
        if(!helpers::containsIf(sets_, [package](const Set& set) { return set.package == package; }))
        {
            av::SetInfo info;
            info.id = package->id;
            info.title =
              package->isExperimental ? helpers::format(_("%1% (experimental)"), package->title) : package->title;
            sets_.push_back(Set{package, info, av::readPackageImages(package->dir)});
        }
    }

    auto* cbSet = getCtrl<ctrlComboBox>(ID_cbSet);
    const hdAssets::PackageInfo* active = hdAssets::getActivePackage();
    for(unsigned i = 0; i < sets_.size(); ++i)
    {
        const Set& set = sets_[i];
        if(set.package && set.package->isCrafted && !craftedIdx_)
            craftedIdx_ = i;
        const bool isActive = set.package && set.package == active;
        if(isActive || !setIdx_)
            setIdx_ = i;
        cbSet->addItem(isActive ? helpers::format(_("%1% (in the game)"), set.info.title) : set.info.title);
    }
    if(setIdx_)
        cbSet->setSelection(*setIdx_);
}

Rect dskAssetViewer::getPictureRect(const unsigned frameId) const
{
    const Rect rect = getCtrl<Window>(frameId)->getDrawRect();
    const auto inset = static_cast<int>(scaleIf(Extent::all(PICTURE_INSET)).x);
    const auto width = static_cast<int>(rect.getSize().x) - 2 * inset;
    const auto height = static_cast<int>(rect.getSize().y) - 2 * inset;
    if(width <= 0 || height <= 0)
        return rect;
    return Rect(rect.left + inset, rect.top + inset, static_cast<unsigned>(width), static_cast<unsigned>(height));
}

bool dskAssetViewer::isOffered()
{
    return graphicsMod::uiTheme::isActive();
}

void dskAssetViewer::drawImpl()
{
    Desktop::drawImpl();
    if(original_)
        av::drawOriginal(*original_, getPictureRect(ID_dpOriginal), PLAYER_COLORS[0]);
    if(isVersionMissing_)
        av::drawMissingMark(getPictureRect(ID_dpVersion), MISSING_COLOR);
    else
        av::drawHdPicture(hdPicture_, getPictureRect(ID_dpVersion), PLAYER_COLORS[0]);
}

void dskAssetViewer::msgButtonClick(const unsigned ctrl_id)
{
    switch(ctrl_id)
    {
        case ID_btBack: WINDOWMANAGER.switchTo(std::make_unique<dskReturnToFuture>()); break;
        case ID_btPrevious:
        case ID_btNext:
            if(group_ && !group_->images.empty())
            {
                const auto numImages = static_cast<unsigned>(group_->images.size());
                imageIdx_ = (imageIdx_ + (ctrl_id == ID_btNext ? 1u : numImages - 1u)) % numImages;
                showImage();
            }
            break;
    }
}

void dskAssetViewer::msgComboSelectItem(const unsigned ctrl_id, const unsigned selection)
{
    switch(ctrl_id)
    {
        case ID_cbSet:
            setIdx_ = selection;
            showSet();
            fillGroups();
            break;
        case ID_cbCategory: fillPeople(); break;
        case ID_cbPeople: fillGroups(); break;
    }
}

void dskAssetViewer::msgTableSelectItem(const unsigned ctrl_id, const std::optional<unsigned>& selection)
{
    if(ctrl_id != ID_tblGroups)
        return;
    group_ = nullptr;
    if(selection)
    {
        const unsigned groupIdx =
          std::stoul(getCtrl<ctrlTable>(ID_tblGroups)->getItemText(*selection, GROUP_INDEX_COLUMN));
        RTTR_Assert(groupIdx < groups_.size());
        group_ = groups_[groupIdx];
    }
    imageIdx_ = 0;
    showImage();
}

std::optional<av::PackageView> dskAssetViewer::getView() const
{
    if(!setIdx_ || !sets_[*setIdx_].images)
        return std::nullopt;
    const Set& set = sets_[*setIdx_];
    if(!set.package)
        return av::PackageView(*set.images, false, nullptr);
    const av::PackageImages* crafted =
      craftedIdx_ && sets_[*craftedIdx_].images ? &*sets_[*craftedIdx_].images : nullptr;
    return av::PackageView(*set.images, set.package->isCrafted, crafted);
}

void dskAssetViewer::showSet()
{
    const Set* set = setIdx_ ? &sets_[*setIdx_] : nullptr;
    std::string text = set ? describe(set->info) : "";
    if(set && !set->package)
        text =
          text.empty() ? _("Only for viewing, not in the game") : helpers::format(_("%1% | only for viewing"), text);
    getCtrl<ctrlText>(ID_txtSetInfo)->setText(text);
}

void dskAssetViewer::fillPeople()
{
    auto* cbPeople = getCtrl<ctrlComboBox>(ID_cbPeople);
    cbPeople->deleteAllItems();
    people_.clear();
    const auto& category = getCtrl<ctrlComboBox>(ID_cbCategory)->getSelection();
    if(catalog_ && category)
        people_ = av::getPeople(*catalog_, catalog_->categories[*category].id);
    cbPeople->addItem(_("All"));
    for(const std::string& people : people_)
        cbPeople->addItem(_(people));
    cbPeople->setSelection(0);
    fillGroups();
}

void dskAssetViewer::fillGroups()
{
    auto* table = getCtrl<ctrlTable>(ID_tblGroups);
    // The shown image stays if its group is still in the list (another package chosen)
    const av::Group* keptGroup = group_;
    const unsigned keptImageIdx = imageIdx_;
    table->deleteAllItems();
    groups_.clear();
    const auto& category = getCtrl<ctrlComboBox>(ID_cbCategory)->getSelection();
    const auto& people = getCtrl<ctrlComboBox>(ID_cbPeople)->getSelection();
    if(catalog_ && category)
    {
        std::optional<std::string> wantedPeople;
        if(people && *people > 0u)
            wantedPeople = people_[*people - 1u];
        groups_ = av::filterGroups(*catalog_, catalog_->categories[*category].id, wantedPeople);
    }
    const std::optional<av::PackageView> view = getView();
    std::optional<unsigned> keptRow;
    for(unsigned i = 0; i < groups_.size(); ++i)
    {
        const std::string status = view ? _(getStatusName(view->getStatus(*groups_[i]))) : "";
        table->addRow({getGroupName(*groups_[i]), status, std::to_string(i)});
        if(groups_[i] == keptGroup)
            keptRow = i;
    }
    if(keptRow)
    {
        table->setSelection(keptRow);
        imageIdx_ = keptImageIdx;
        showImage();
    } else if(!groups_.empty())
        table->setSelection(0u);
    else
        showImage();
}

void dskAssetViewer::showImage()
{
    const Set* set = setIdx_ ? &sets_[*setIdx_] : nullptr;
    getCtrl<ctrlText>(ID_txtVersion)->setText(set ? set->info.title : "");
    auto* versionField = getCtrl<ctrlTextDeepening>(ID_dpVersion);
    versionField->setText("");
    auto* info = getCtrl<ctrlMultiline>(ID_mlInfo);
    info->clear();
    original_ = nullptr;
    hdPicture_ = av::HdPicture{};
    isVersionMissing_ = false;
    getCtrl<ctrlText>(ID_txtImage)->setText("");
    if(!catalog_)
    {
        info->addString(_("No list of the graphics: install the HD packages again."), COLOR_YELLOW);
        return;
    }
    if(set && !set->images)
    {
        info->addString(set->package ? _("This package has no list of its graphics: install it again.") :
                                       _("This set has no list of its graphics: add it again."),
                        COLOR_YELLOW);
    }
    if(!group_ || group_->images.empty())
        return;
    RTTR_Assert(imageIdx_ < group_->images.size());
    const av::ImageId& id = group_->images[imageIdx_];
    original_ = pictures_.getOriginal(id);
    getCtrl<ctrlText>(ID_txtImage)
      ->setText(helpers::format(_("Image %1% of %2%"), imageIdx_ + 1, group_->images.size()));

    info->addString(helpers::format(_("Graphic: %1%, %2% %3%"), group_->id,
                                    boost::filesystem::path(id.first).filename().string(), id.second),
                    COLOR_YELLOW);
    const std::optional<av::PackageView> view = getView();
    if(!view)
        return;
    const av::PackageView::Shown shown = view->getImage(id);
    info->addString(helpers::format(_("Status: %1%"), _(getStatusName(shown.status))), COLOR_YELLOW);
    if(!shown.image)
    {
        isVersionMissing_ = true;
        versionField->setText(_("not converted"));
        return;
    }
    hdPicture_ = av::loadHdPicture(*shown.image);
    const av::PackageImage& image = *shown.image;
    const std::pair<const char*, const std::string*> texts[] = {{gettext_noop("Model: %1%"), &image.model},
                                                                {gettext_noop("Method: %1%"), &image.method},
                                                                {gettext_noop("Source: %1%"), &image.source}};
    for(const auto& [format, text] : texts)
    {
        if(!text->empty())
            info->addString(helpers::format(_(format), *text), COLOR_WHITE);
    }
    if(image.seed)
        info->addString(helpers::format(_("Seed: %1%"), *image.seed), COLOR_WHITE);
    if(!image.description.empty())
        info->addString(helpers::format(_("Description: %1%"), image.description), COLOR_WHITE);
    if(image.model.empty() && image.method.empty() && image.description.empty())
        info->addString(_("Nothing is known of how it was made."), COLOR_WHITE);
}
