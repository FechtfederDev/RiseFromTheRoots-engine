// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "dskAssetViewer.h"
#include "Loader.h"
#include "WindowManager.h"
#include "controls/ctrlComboBox.h"
#include "controls/ctrlDeepening.h"
#include "controls/ctrlEdit.h"
#include "controls/ctrlMultiline.h"
#include "controls/ctrlTable.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextDeepening.h"
#include "driver/KeyEvent.h"
#include "drivers/VideoDriverWrapper.h"
#include "dskReturnToFuture.h"
#include "graphicsMod/assetViewer/ShaderEffects.h"
#include "graphicsMod/ui/UiTheme.h"
#include "hd/HdPackages.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "helpers/format.hpp"
#include "ogl/FontStyle.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "gameTypes/BuildingType.h"
#include "gameData/BuildingConsts.h"
#include "gameData/GameConsts.h"
#include "s25util/colors.h"
#include <s25util/utf8.h>
#include <boost/filesystem/path.hpp>
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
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
    ID_mlSetInfo,
    ID_txtCategory,
    ID_cbCategory,
    ID_txtPeople,
    ID_cbPeople,
    ID_txtSearch,
    ID_edSearch,
    ID_tblGroups,
    ID_txtOriginal,
    ID_txtVersion,
    ID_dpOriginal,
    ID_dpVersion,
    ID_btPrevious,
    ID_txtImage,
    ID_btNext,
    ID_dpInfo,
    ID_mlInfo,
    ID_btBack,
    /// Texts of the coverage of the categories, one for each
    ID_txtCoverage
};

/// Layout in the units of the menus (800 x 600): the choice of the set and what is known of it at the top, beside it
/// the coverage of the categories by the set, below the list on the left, the two pictures and the information on the
/// right
constexpr int LIST_LEFT = 20;
constexpr int LIST_WIDTH = 290;
constexpr int COMBO_LEFT = 110;
constexpr Extent COMBO_SIZE(200, 20);
/// The choice of the set is wider, its entries name the model
constexpr Extent SET_COMBO_SIZE(420, 20);
/// Height of the opened list of a combo box
constexpr unsigned short COMBO_LIST_HEIGHT = 200;
constexpr int SET_TOP = 60;
constexpr int ROW_HEIGHT = 26;
/// What is known of the set takes up to two lines
constexpr int SET_INFO_HEIGHT = 36;
constexpr int ROW_TOP = SET_TOP + ROW_HEIGHT + SET_INFO_HEIGHT;
constexpr int TABLE_TOP = ROW_TOP + 3 * ROW_HEIGHT + 2;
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
/// Free space between the frame of the information and its text
constexpr int INFO_INSET = 5;
/// The coverage in columns right of the choice of the set and what is known of it, above the pictures
constexpr int COVERAGE_LEFT = 550;
constexpr int COVERAGE_TOP = 30;
constexpr int COVERAGE_BOTTOM = ROW_TOP - 4;
constexpr unsigned COVERAGE_COLUMNS = 2;
constexpr int COVERAGE_COLUMN_WIDTH = (VIEW_RIGHT + LIST_LEFT / 2 - COVERAGE_LEFT) / COVERAGE_COLUMNS;
constexpr int SET_INFO_WIDTH = COVERAGE_LEFT - LIST_LEFT / 2 - LIST_LEFT;
/// Columns of the table: the mark of an entry with parts, its name and status, and hidden the index of the entry in
/// entries_ and of the part in it (empty for the entry itself), as the table may sort its rows
enum
{
    MARK_COLUMN,
    NAME_COLUMN,
    STATUS_COLUMN,
    ENTRY_COLUMN,
    PART_COLUMN
};
/// Marks of an entry whose parts are hidden or shown
constexpr const char* CLOSED_MARK = "+";
constexpr const char* OPEN_MARK = "-";
/// Space before the name of a part, below its entry
constexpr const char* PART_INDENT = "   ";
/// Names of the states of the parts of a building in the ids of the catalog; other states are shown as they are
constexpr std::array<std::pair<const char*, const char*>, 3> PART_NAMES{{{"rohbau", gettext_noop("Under construction")},
                                                                         {"tuer", gettext_noop("Door")},
                                                                         {"steht", gettext_noop("Standing still")}}};
/// An animation plays at the basic speed of the global animations of the game: the eight images most of them have in
/// one unit of them
constexpr unsigned IMAGES_PER_ANIMATION_UNIT = 8;
/// Names of buildings in the catalog that differ from BUILDING_NAMES by more than spaces and case
constexpr std::array<std::pair<const char*, BuildingType>, 1> BUILDING_ALIASES{
  {{"DonkeyBreeder", BuildingType::DonkeyBreeder}}};

const char* getStatusName(av::Status status)
{
    switch(status)
    {
        case av::Status::Converted: return gettext_noop("converted");
        case av::Status::ConvertedCrafted: return gettext_noop("converted - RttF");
        case av::Status::Crafted: return gettext_noop("missing - RttF");
        case av::Status::Shader: return gettext_noop("RttF (shader)");
        case av::Status::Partly: return gettext_noop("partly");
        case av::Status::Missing: return gettext_noop("missing");
    }
    return "";
}

/// The game shows a crafted graphic or a shader of the mod for the image
bool isCraftedShown(av::Status status)
{
    return status == av::Status::ConvertedCrafted || status == av::Status::Crafted || status == av::Status::Shader;
}

/// Color of the mark of a version the chosen set does not have
constexpr unsigned MISSING_COLOR = 0xFFE05040;
/// Title and color of a crafted version, the graphics of Return to the Future
constexpr const char* CRAFTED_TITLE = "RttF";
constexpr unsigned CRAFTED_COLOR = 0xFF60D0A0;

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

/// The id without the category of the group, which the list shows above it
std::string getName(const std::string& id, const av::Group& group)
{
    const std::string prefix = group.category + "/";
    return id.compare(0, prefix.size(), prefix) == 0 ? id.substr(prefix.size()) : id;
}

/// The name in lower case without spaces
std::string getComparable(const std::string& name)
{
    std::string result;
    for(const char c : name)
    {
        if(c != ' ')
            result += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return result;
}

/// Name of a building of the catalog in the language of the game, as it is if the game does not know it
std::string getBuildingName(const std::string& building)
{
    const auto alias = helpers::findIf(BUILDING_ALIASES, [&building](const auto& a) { return building == a.first; });
    if(alias != BUILDING_ALIASES.end())
        return _(BUILDING_NAMES[alias->second]);
    const std::string comparable = getComparable(building);
    for(const auto type : helpers::enumRange<BuildingType>())
    {
        if(*BUILDING_NAMES[type] && getComparable(BUILDING_NAMES[type]) == comparable)
            return _(BUILDING_NAMES[type]);
    }
    return building;
}

std::string getEntryName(const av::ListEntry& entry)
{
    if(entry.building.empty())
        return getName(entry.id, *entry.group);
    return helpers::format(_("%1% - %2%"), _(entry.people), getBuildingName(entry.building));
}

std::string getPartName(const av::ListPart& part)
{
    if(part.imageIdx)
        return PART_INDENT + helpers::format(_("Image %1% of %2%"), *part.imageIdx + 1, part.group->images.size());
    if(part.isWinter && part.state == av::FINISHED_STATE)
        return PART_INDENT + std::string(_("Winter"));
    const auto it = helpers::findIf(PART_NAMES, [&part](const auto& name) { return part.state == name.first; });
    const std::string name = it == PART_NAMES.end() ? part.state : std::string(_(it->second));
    return PART_INDENT + (part.isWinter ? helpers::format(_("%1% (winter)"), name) : name);
}

/// The text in small letters (also those of Latin-1 like the umlauts) to compare it without its case
std::u32string getFolded(const std::string& text)
{
    // Capital letters of Latin-1 but the sign of multiplication are 32 before their small letters
    constexpr char32_t FIRST_CAPITAL = 0xC0, LAST_CAPITAL = 0xDE, MULTIPLICATION_SIGN = 0xD7;
    std::u32string folded = s25util::utf8to32(text);
    for(char32_t& c : folded)
    {
        if((c >= U'A' && c <= U'Z') || (c >= FIRST_CAPITAL && c <= LAST_CAPITAL && c != MULTIPLICATION_SIGN))
            c += U'a' - U'A';
    }
    return folded;
}

/// The entry is shown for the search: its name or that of a part (not an image) has the text (folded), every entry
/// for none
bool isFound(const av::ListEntry& entry, const std::u32string& search)
{
    const auto has = [&search](const std::string& name) {
        return getFolded(name).find(search) != std::u32string::npos;
    };
    return search.empty() || has(getEntryName(entry))
           || std::any_of(entry.parts.begin(), entry.parts.end(),
                          [&has](const av::ListPart& part) { return !part.imageIdx && has(getPartName(part)); });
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
    addMultiline(ID_mlSetInfo, DrawPoint(LIST_LEFT, SET_TOP + ROW_HEIGHT), Extent(SET_INFO_WIDTH, SET_INFO_HEIGHT),
                 TextureColor::Grey, NormalFont)
      ->showBackground(false);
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
    addText(ID_txtSearch, DrawPoint(LIST_LEFT, top + 3), _("Search:"), COLOR_YELLOW, FontStyle{}, NormalFont);
    addEdit(ID_edSearch, DrawPoint(COMBO_LEFT, top), COMBO_SIZE, TextureColor::Grey, NormalFont, 0, false, false, true);
    using SRT = ctrlTable::SortType;
    addTable(ID_tblGroups, DrawPoint(LIST_LEFT, TABLE_TOP), Extent(LIST_WIDTH, CONTENT_BOTTOM - TABLE_TOP),
             TextureColor::Grey, NormalFont,
             ctrlTable::Columns{{"", 14, SRT::String},
                                {_("Graphic"), 164, SRT::String},
                                {_("Status"), 92, SRT::String},
                                {"", 0, SRT::Default},
                                {"", 0, SRT::Default}});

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
    // The text has its own margin inside the frame: the one of the multiline is in pixels and thinner than the frame
    // when the interface is scaled up
    const Extent infoSize(VIEW_RIGHT - VIEW_LEFT, CONTENT_BOTTOM - INFO_TOP);
    addTextDeepening(ID_dpInfo, DrawPoint(VIEW_LEFT, INFO_TOP), infoSize, TextureColor::Grey, "", NormalFont,
                     COLOR_YELLOW);
    addMultiline(ID_mlInfo, DrawPoint(VIEW_LEFT + INFO_INSET, INFO_TOP + INFO_INSET),
                 infoSize - Extent::all(2 * INFO_INSET), TextureColor::Grey, NormalFont)
      ->showBackground(false);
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
        addCoverage();
    }
    showSet();
    fillPeople();
}

void dskAssetViewer::addCoverage()
{
    const auto numCategories = static_cast<unsigned>(catalog_->categories.size());
    const unsigned numRows = (numCategories + COVERAGE_COLUMNS - 1u) / COVERAGE_COLUMNS;
    if(numRows == 0u)
        return;
    const int rowHeight = (COVERAGE_BOTTOM - COVERAGE_TOP) / static_cast<int>(numRows);
    const auto maxWidth = static_cast<unsigned short>(scaleIf(Extent(COVERAGE_COLUMN_WIDTH - LIST_LEFT / 2, 0)).x);
    for(unsigned i = 0; i < numCategories; ++i)
    {
        const DrawPoint pos(COVERAGE_LEFT + static_cast<int>(i / numRows) * COVERAGE_COLUMN_WIDTH,
                            COVERAGE_TOP + static_cast<int>(i % numRows) * rowHeight);
        addText(ID_txtCoverage + i, pos, "", COLOR_WHITE, FontStyle{}, SmallFont)->setMaxWidth(maxWidth);
    }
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
    if(!group_ || group_->images.empty())
        return;
    const unsigned imageIdx = getDrawnImageIdx();
    if(isPlaying_ && imageIdx != playedImageIdx_)
    {
        playedImageIdx_ = imageIdx;
        getCtrl<ctrlText>(ID_txtImage)
          ->setText(helpers::format(_("Animation: image %1% of %2%"), imageIdx + 1, group_->images.size()));
    }
    // Both pictures show the same image
    const av::ImageId& id = group_->images[imageIdx];
    if(glArchivItem_BitmapBase* original = pictures_.getOriginal(id))
        av::drawOriginal(*original, getPictureRect(ID_dpOriginal), PLAYER_COLORS[0]);
    if(!view_)
        return;
    const av::PackageView::Shown shown = view_->getImage(id);
    const av::PackageImage* image = isPackageImageShown_ && shown.packageImage ? shown.packageImage : shown.image;
    if(image)
        av::drawHdPicture(getHdPicture(*image), getPictureRect(ID_dpVersion), PLAYER_COLORS[0]);
    else if(shown.status != av::Status::Shader)
        av::drawMissingMark(getPictureRect(ID_dpVersion), MISSING_COLOR);
}

unsigned dskAssetViewer::getDrawnImageIdx() const
{
    if(!isPlaying_)
        return imageIdx_;
    const uint64_t elapsedMs = VIDEODRIVER.getTickCount() - playStart_;
    const uint64_t unitMs = ANIMATION_UNIT.count();
    return static_cast<unsigned>(elapsedMs * IMAGES_PER_ANIMATION_UNIT / unitMs % group_->images.size());
}

const av::HdPicture& dskAssetViewer::getHdPicture(const av::PackageImage& image)
{
    auto it = hdPictures_.find(image.picture);
    if(it == hdPictures_.end())
        it = hdPictures_.emplace(image.picture, av::loadHdPicture(image)).first;
    return it->second;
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
                if(isPlaying_)
                {
                    imageIdx_ = getDrawnImageIdx();
                    isPlaying_ = false;
                }
                browse(ctrl_id == ID_btNext);
            }
            break;
    }
}

void dskAssetViewer::browse(const bool isForward)
{
    // Each image, after the crafted version the game shows the version of the set if it has its own
    const auto numImages = static_cast<unsigned>(group_->images.size());
    const auto hasPackageImage = [this](const unsigned idx) {
        return view_ && view_->getImage(group_->images[idx]).packageImage;
    };
    if(isForward)
    {
        if(!isPackageImageShown_ && hasPackageImage(imageIdx_))
            isPackageImageShown_ = true;
        else
        {
            imageIdx_ = (imageIdx_ + 1u) % numImages;
            isPackageImageShown_ = false;
        }
    } else if(isPackageImageShown_)
        isPackageImageShown_ = false;
    else
    {
        imageIdx_ = (imageIdx_ + numImages - 1u) % numImages;
        isPackageImageShown_ = hasPackageImage(imageIdx_);
    }
    showImage();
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
        case ID_cbCategory:
            showCoverage();
            fillPeople();
            break;
        case ID_cbPeople: fillGroups(); break;
    }
}

bool dskAssetViewer::msgKeyDown(const KeyEvent& ke)
{
    // Left and right open and close a building like a folder of a tree, unless they move in the search
    if((ke.kt != KeyType::Left && ke.kt != KeyType::Right) || getCtrl<ctrlEdit>(ID_edSearch)->hasFocus())
        return false;
    const auto& selection = getCtrl<ctrlTable>(ID_tblGroups)->getSelection();
    if(!selection)
        return false;
    const RowKey key = getRowKey(*selection);
    const av::ListEntry& entry = entries_[key.entryIdx];
    if(entry.parts.empty() || (ke.kt == KeyType::Right && key.partIdx))
        return false;
    if(ke.kt == KeyType::Right)
    {
        if(openEntryIdx_ != key.entryIdx)
            openEntry(key.entryIdx);
        return true;
    }
    // From a part to its entry (a part is shown only below its open entry)
    if(key.partIdx)
        showGroup(entry.group, std::nullopt);
    if(openEntryIdx_ == key.entryIdx)
        openEntry(std::nullopt);
    return true;
}

void dskAssetViewer::msgEditChange(const unsigned ctrl_id)
{
    if(ctrl_id == ID_edSearch)
        fillGroups();
}

void dskAssetViewer::msgTableSelectItem(const unsigned ctrl_id, const std::optional<unsigned>& selection)
{
    if(ctrl_id != ID_tblGroups || isChangingRows_)
        return;
    if(!isLaidOut())
    {
        // The rows were sorted: the parts follow their entry again and the shown group stays
        openEntry(openEntryIdx_);
        return;
    }
    const av::Group* group = nullptr;
    std::optional<unsigned> imageIdx;
    if(selection)
    {
        const RowKey key = getRowKey(*selection);
        const av::ListEntry& entry = entries_[key.entryIdx];
        group = key.partIdx ? entry.parts[*key.partIdx].group : entry.group;
        imageIdx = key.partIdx ? entry.parts[*key.partIdx].imageIdx : std::nullopt;
    }
    isSelectedAgain_ =
      group && group == group_ && isImageRowShown_ == imageIdx.has_value() && (!imageIdx || *imageIdx == imageIdx_);
    showGroup(group, imageIdx);
}

void dskAssetViewer::showGroup(const av::Group* group, const std::optional<unsigned>& imageIdx)
{
    RTTR_Assert(!imageIdx || (group && *imageIdx < group->images.size()));
    group_ = group;
    imageIdx_ = imageIdx.value_or(0u);
    isImageRowShown_ = imageIdx.has_value();
    isPackageImageShown_ = false;
    isPlaying_ = group && group->isAnimation && group->images.size() > 1u && !imageIdx;
    playStart_ = VIDEODRIVER.getTickCount();
    playedImageIdx_ = 0;
    showImage();
}

void dskAssetViewer::msgTableLeftButton(const unsigned ctrl_id, const std::optional<unsigned>& selection)
{
    if(ctrl_id != ID_tblGroups || !selection)
        return;
    const RowKey key = getRowKey(*selection);
    const av::ListEntry& entry = entries_[key.entryIdx];
    if(key.partIdx || entry.parts.empty())
        return;
    // The images of a group open on a click on the shown group, the first click shows it
    const bool isOpenedByClick = !entry.parts.front().imageIdx || isSelectedAgain_;
    if(openEntryIdx_ != key.entryIdx)
    {
        if(isOpenedByClick)
            openEntry(key.entryIdx);
    } else if(isSelectedAgain_)
    {
        openEntry(std::nullopt);
    }
}

dskAssetViewer::RowKey dskAssetViewer::getRowKey(const unsigned row) const
{
    const auto* table = getCtrl<ctrlTable>(ID_tblGroups);
    const std::string& part = table->getItemText(row, PART_COLUMN);
    const RowKey key{static_cast<unsigned>(std::stoul(table->getItemText(row, ENTRY_COLUMN))),
                     part.empty() ? std::nullopt : std::optional<unsigned>(std::stoul(part))};
    RTTR_Assert(key.entryIdx < entries_.size());
    RTTR_Assert(!key.partIdx || *key.partIdx < entries_[key.entryIdx].parts.size());
    return key;
}

std::optional<unsigned> dskAssetViewer::findRow(const RowKey& key) const
{
    const unsigned numRows = getCtrl<ctrlTable>(ID_tblGroups)->getNumRows();
    for(unsigned row = 0; row < numRows; ++row)
    {
        const RowKey rowKey = getRowKey(row);
        if(rowKey.entryIdx == key.entryIdx && rowKey.partIdx == key.partIdx)
            return row;
    }
    return std::nullopt;
}

std::optional<unsigned> dskAssetViewer::findRow(const av::Group& group, const std::optional<unsigned>& imageIdx) const
{
    for(unsigned i = 0; i < entries_.size(); ++i)
    {
        if(entries_[i].group == &group && !imageIdx)
            return findRow(RowKey{i, std::nullopt});
        const auto partIdx = helpers::indexOfIf(entries_[i].parts, [&group, &imageIdx](const av::ListPart& part) {
            return part.group == &group && part.imageIdx == imageIdx;
        });
        if(partIdx >= 0)
            return findRow(RowKey{i, static_cast<unsigned>(partIdx)});
    }
    return std::nullopt;
}

std::optional<unsigned> dskAssetViewer::findShownRow() const
{
    if(!group_)
        return std::nullopt;
    return findRow(*group_, isImageRowShown_ ? std::optional<unsigned>(imageIdx_) : std::nullopt);
}

std::vector<std::string> dskAssetViewer::makeRow(const RowKey& key) const
{
    const av::ListEntry& entry = entries_[key.entryIdx];
    const av::ListPart* part = key.partIdx ? &entry.parts[*key.partIdx] : nullptr;
    const av::Group& group = part ? *part->group : *entry.group;
    std::string mark;
    if(!part && !entry.parts.empty())
        mark = openEntryIdx_ == key.entryIdx ? OPEN_MARK : CLOSED_MARK;
    std::string status;
    if(view_)
    {
        status = _(getStatusName(part && part->imageIdx ? view_->getImage(group.images[*part->imageIdx]).status :
                                                          view_->getStatus(group)));
    }
    return {mark, part ? getPartName(*part) : getEntryName(entry), status, std::to_string(key.entryIdx),
            key.partIdx ? std::to_string(*key.partIdx) : ""};
}

bool dskAssetViewer::isLaidOut() const
{
    const unsigned numRows = getCtrl<ctrlTable>(ID_tblGroups)->getNumRows();
    for(unsigned row = 0; row < numRows;)
    {
        const RowKey key = getRowKey(row++);
        if(key.partIdx)
            return false;
        if(key.entryIdx != openEntryIdx_)
            continue;
        for(unsigned partIdx = 0; partIdx < entries_[key.entryIdx].parts.size(); ++partIdx, ++row)
        {
            if(row >= numRows || getRowKey(row).partIdx != partIdx)
                return false;
        }
    }
    return true;
}

void dskAssetViewer::openEntry(const std::optional<unsigned>& entryIdx)
{
    RTTR_Assert(!entryIdx || *entryIdx < entries_.size());
    auto* table = getCtrl<ctrlTable>(ID_tblGroups);
    isChangingRows_ = true;
    for(unsigned row = table->getNumRows(); row > 0u; --row)
    {
        if(getRowKey(row - 1u).partIdx)
            table->removeRow(row - 1u);
    }
    const std::optional<unsigned> closedIdx = openEntryIdx_;
    openEntryIdx_ = entryIdx;
    for(const std::optional<unsigned>& idx : {closedIdx, entryIdx})
    {
        // The mark of the entry changes with its row
        if(const std::optional<unsigned> row = idx ? findRow(RowKey{*idx, std::nullopt}) : std::nullopt)
        {
            table->removeRow(*row);
            table->insertRow(*row, makeRow(RowKey{*idx, std::nullopt}));
        }
    }
    const std::optional<unsigned> entryRow = entryIdx ? findRow(RowKey{*entryIdx, std::nullopt}) : std::nullopt;
    if(entryRow)
    {
        const auto numParts = static_cast<unsigned>(entries_[*entryIdx].parts.size());
        for(unsigned partIdx = 0; partIdx < numParts; ++partIdx)
            table->insertRow(*entryRow + 1u + partIdx, makeRow(RowKey{*entryIdx, partIdx}));
        // Scroll the parts into view
        table->setSelection(*entryRow + numParts);
    }
    table->setSelection(findShownRow());
    isChangingRows_ = false;
}

void dskAssetViewer::fillGroups()
{
    auto* table = getCtrl<ctrlTable>(ID_tblGroups);
    // The shown image stays if its group is still in the list (another package chosen), an animation plays on
    const av::Group* keptGroup = group_;
    const unsigned keptImageIdx = imageIdx_;
    const std::optional<unsigned> keptImageRow = isImageRowShown_ ? std::optional<unsigned>(imageIdx_) : std::nullopt;
    const bool wasPlaying = isPlaying_;
    const unsigned keptPlayStart = playStart_;
    table->deleteAllItems();
    entries_.clear();
    openEntryIdx_.reset();
    const auto& category = getCtrl<ctrlComboBox>(ID_cbCategory)->getSelection();
    const auto& people = getCtrl<ctrlComboBox>(ID_cbPeople)->getSelection();
    if(catalog_ && category)
    {
        std::optional<std::string> wantedPeople;
        if(people && *people > 0u)
            wantedPeople = people_[*people - 1u];
        entries_ = av::makeEntries(
          av::filterGroups(*catalog_, catalog_->categories[*category].id, wantedPeople),
          [this](const av::Group& group, const av::Group& other) { return pictures_.isSameOriginal(group, other); });
    }
    const std::u32string search = getFolded(getCtrl<ctrlEdit>(ID_edSearch)->getText());
    for(unsigned i = 0; i < entries_.size(); ++i)
    {
        if(isFound(entries_[i], search))
            table->addRow(makeRow(RowKey{i, std::nullopt}));
    }
    std::optional<unsigned> keptRow = keptGroup ? findRow(*keptGroup, keptImageRow) : std::nullopt;
    if(!keptRow && keptGroup)
    {
        // A part of an entry: open it
        const auto entryIdx = helpers::indexOfIf(entries_, [keptGroup, &keptImageRow](const av::ListEntry& entry) {
            return helpers::containsIf(entry.parts, [keptGroup, &keptImageRow](const av::ListPart& part) {
                return part.group == keptGroup && part.imageIdx == keptImageRow;
            });
        });
        if(entryIdx >= 0)
        {
            openEntry(static_cast<unsigned>(entryIdx));
            keptRow = findRow(*keptGroup, keptImageRow);
        }
    }
    if(keptRow)
    {
        table->setSelection(keptRow);
        imageIdx_ = keptImageIdx;
        isPlaying_ = wasPlaying;
        playStart_ = keptPlayStart;
        showImage();
    } else if(table->getNumRows() > 0u)
        table->setSelection(0u);
    else
    {
        // Nothing in the list (or nothing found) shows nothing
        showGroup(nullptr, std::nullopt);
    }
}

void dskAssetViewer::showSet()
{
    const Set* set = setIdx_ ? &sets_[*setIdx_] : nullptr;
    view_.reset();
    if(set && set->images)
    {
        if(!set->package)
            view_.emplace(*set->images, false, nullptr);
        else
        {
            const av::PackageImages* crafted =
              craftedIdx_ && sets_[*craftedIdx_].images ? &*sets_[*craftedIdx_].images : nullptr;
            view_.emplace(*set->images, set->package->isCrafted, crafted, av::isDrawnByShader);
        }
    }
    std::string text = set ? describe(set->info) : "";
    if(set && !set->package)
        text =
          text.empty() ? _("Only for viewing, not in the game") : helpers::format(_("%1% | only for viewing"), text);
    auto* setInfo = getCtrl<ctrlMultiline>(ID_mlSetInfo);
    setInfo->clear();
    setInfo->addString(text, COLOR_WHITE, false);
    coverage_ = catalog_ && view_ ? av::getCoverage(*catalog_, *view_) : std::vector<av::Coverage>{};
    showCoverage();
}

void dskAssetViewer::showCoverage()
{
    if(!catalog_)
        return;
    const auto& chosen = getCtrl<ctrlComboBox>(ID_cbCategory)->getSelection();
    for(unsigned i = 0; i < catalog_->categories.size(); ++i)
    {
        auto* text = getCtrl<ctrlText>(ID_txtCoverage + i);
        const std::string title = _(catalog_->categories[i].title);
        if(i >= coverage_.size())
            text->setText(title);
        else if(coverage_[i].numCrafted == 0u)
            text->setText(helpers::format(_("%1% %2%/%3%"), title, coverage_[i].numConverted, coverage_[i].numImages));
        else
        {
            text->setText(helpers::format(_("%1% %2%/%3% (+%4% RttF)"), title, coverage_[i].numConverted,
                                          coverage_[i].numImages, coverage_[i].numCrafted));
        }
        text->setTextColor(chosen == i ? COLOR_ORANGE : COLOR_WHITE);
    }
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

void dskAssetViewer::showImage()
{
    const Set* set = setIdx_ ? &sets_[*setIdx_] : nullptr;
    auto* versionTitle = getCtrl<ctrlText>(ID_txtVersion);
    versionTitle->setText(set ? set->info.title : "");
    versionTitle->setTextColor(COLOR_YELLOW);
    auto* versionField = getCtrl<ctrlTextDeepening>(ID_dpVersion);
    versionField->setText("");
    versionField->setTextColor(MISSING_COLOR);
    auto* info = getCtrl<ctrlMultiline>(ID_mlInfo);
    info->clear();
    hdPictures_.clear();
    auto* imageText = getCtrl<ctrlText>(ID_txtImage);
    imageText->setText("");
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
    const auto numImages = group_->images.size();
    if(isPlaying_)
    {
        imageText->setText(helpers::format(_("Animation: image %1% of %2%"), playedImageIdx_ + 1, numImages));
        info->addString(helpers::format(_("Graphic: %1%, animation of %2% images"), group_->id, numImages),
                        COLOR_YELLOW);
    } else
    {
        const av::ImageId& id = group_->images[imageIdx_];
        imageText->setText(helpers::format(_("Image %1% of %2%"), imageIdx_ + 1, numImages));
        info->addString(helpers::format(_("Graphic: %1%, %2% %3%"), group_->id,
                                        boost::filesystem::path(id.first).filename().string(), id.second),
                        COLOR_YELLOW);
    }
    if(!view_)
        return;
    // An animation tells what is known of its first image the game shows a version of
    unsigned infoIdx = imageIdx_;
    if(isPlaying_)
    {
        const auto shownIdx = helpers::indexOfIf(
          group_->images, [this](const av::ImageId& image) { return view_->getImage(image).image != nullptr; });
        infoIdx = shownIdx >= 0 ? static_cast<unsigned>(shownIdx) : 0u;
    }
    const av::PackageView::Shown shown = view_->getImage(group_->images[infoIdx]);
    const av::Status status = isPlaying_ ? view_->getStatus(*group_) : shown.status;
    isPackageImageShown_ = isPackageImageShown_ && shown.packageImage && !isPlaying_;
    const bool isCrafted = isCraftedShown(status) && !isPackageImageShown_;
    const bool isShader = status == av::Status::Shader && !isPackageImageShown_;
    info->addString(helpers::format(_("Status: %1%"), _(getStatusName(status))),
                    isCrafted ? CRAFTED_COLOR : COLOR_YELLOW);
    if(!shown.image && !isShader && !isPackageImageShown_)
    {
        versionField->setText(_("not converted"));
        return;
    }
    if(isCrafted)
    {
        versionTitle->setText(CRAFTED_TITLE);
        versionTitle->setTextColor(CRAFTED_COLOR);
    }
    if(shown.packageImage && !isPlaying_)
    {
        info->addString(_("The set has its own version, the game shows that of RttF: < and > show both."),
                        COLOR_YELLOW);
    }
    if(isShader)
    {
        versionField->setText(_("Shown by a shader of RttF"));
        versionField->setTextColor(CRAFTED_COLOR);
        return;
    }
    const av::PackageImage& image = isPackageImageShown_ ? *shown.packageImage : *shown.image;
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
