// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "dskTexturePackViewer.h"
#include "Loader.h"
#include "RTTR_Assert.h"
#include "WindowManager.h"
#include "controls/ctrlComboBox.h"
#include "controls/ctrlMultiline.h"
#include "controls/ctrlTable.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextDeepening.h"
#include "dskReturnToFuture.h"
#include "graphicsMod/LandscapeChoice.h"
#include "graphicsMod/ui/UiTheme.h"
#include "helpers/format.hpp"
#include "lua/GameDataLoader.h"
#include "ogl/FontStyle.h"
#include "gameData/WorldDescription.h"
#include "s25util/colors.h"
#include <boost/filesystem/path.hpp>
#include <algorithm>
#include <array>
#include <mygettext/mygettext.h>
#include <string>

namespace av = graphicsMod::assetViewer;

namespace {
enum
{
    ID_txtTitle,
    ID_txtPack,
    ID_cbPack,
    ID_txtPackInfo,
    ID_txtSection,
    ID_cbSection,
    ID_tblEntries,
    ID_txtOriginal,
    ID_txtVersion,
    ID_dpOriginal,
    ID_dpVersion,
    ID_btPrevious,
    ID_txtImage,
    ID_btNext,
    ID_mlInfo,
    ID_dpOverview,
    ID_dpOverviewPack,
    ID_txtFolder,
    ID_btBack
};

/// Layout in the units of the menus (800 x 600) as on the page of the asset viewer: the choice of the pack and what it
/// says of itself at the top, below the list on the left, the two pictures and the information on the right
constexpr int LIST_LEFT = 20;
constexpr int LIST_WIDTH = 290;
constexpr int COMBO_LEFT = 120;
constexpr Extent COMBO_SIZE(190, 20);
constexpr Extent PACK_COMBO_SIZE(410, 20);
constexpr unsigned short COMBO_LIST_HEIGHT = 200;
constexpr int PACK_TOP = 70;
constexpr int ROW_HEIGHT = 26;
constexpr int ROW_TOP = PACK_TOP + 2 * ROW_HEIGHT;
constexpr int TABLE_TOP = ROW_TOP + ROW_HEIGHT + 2;
constexpr int CONTENT_BOTTOM = 540;
constexpr int VIEW_LEFT = 330;
constexpr int VIEW_RIGHT = 780;
constexpr int PICTURE_GAP = 20;
constexpr int PICTURE_WIDTH = (VIEW_RIGHT - VIEW_LEFT - PICTURE_GAP) / 2;
constexpr int PICTURE_TOP = ROW_TOP + 16;
constexpr int PICTURE_HEIGHT = 200;
constexpr int PICTURE_INSET = 6;
constexpr int NAVIGATION_TOP = PICTURE_TOP + PICTURE_HEIGHT + 6;
constexpr Extent NAVIGATION_BUTTON_SIZE(30, 20);
constexpr int INFO_TOP = NAVIGATION_TOP + 28;
/// The overview in place of the pictures and the information, the original files left and the pack right as the
/// pictures, below it the folder of the pack
constexpr int FOLDER_TOP = CONTENT_BOTTOM - 16;
constexpr int OVERVIEW_BOTTOM = FOLDER_TOP - 6;
/// Each texture of a rectangle in the overview as tiles x tiles, as on the map
constexpr unsigned OVERVIEW_TILES = 2;
/// Color of the frame of the chosen texture of the overview
constexpr unsigned CHOSEN_COLOR = 0xFFF0C040;
/// Columns of the table: name, status and hidden the index of the entry in its section, as the table may sort
enum
{
    NAME_COLUMN,
    STATUS_COLUMN,
    ENTRY_COLUMN
};
/// Color of the mark of a graphic the pack does not have
constexpr unsigned MISSING_COLOR = 0xFFE05040;
/// Shown where a pack says nothing of itself
constexpr const char* UNKNOWN = gettext_noop("unknown");

const char* getKindName(av::PackSectionKind kind)
{
    switch(kind)
    {
        case av::PackSectionKind::Terrain: return gettext_noop("terrain");
        case av::PackSectionKind::EdgesAndRoads: return gettext_noop("edges and roads");
        case av::PackSectionKind::Trees: return gettext_noop("trees");
        case av::PackSectionKind::Granite: return gettext_noop("granite");
        case av::PackSectionKind::OtherObjects: return gettext_noop("other objects");
    }
    return "";
}

std::string orUnknown(const std::string& text)
{
    return text.empty() ? std::string(_(UNKNOWN)) : text;
}

std::string getImageName(const av::ImageId& id)
{
    return helpers::format("%1% %2%", boost::filesystem::path(id.first).filename().string(), id.second);
}
} // namespace

dskTexturePackViewer::dskTexturePackViewer() : Desktop(LOADER.getImageN("setup013", 0))
{
    addText(ID_txtTitle, DrawPoint(400, 10), _("Texture packs"), COLOR_YELLOW, FontStyle::CENTER, LargeFont);
    addText(ID_txtPack, DrawPoint(LIST_LEFT, PACK_TOP + 3), _("Texture pack:"), COLOR_YELLOW, FontStyle{}, NormalFont);
    addComboBox(ID_cbPack, DrawPoint(COMBO_LEFT, PACK_TOP), PACK_COMBO_SIZE, TextureColor::Grey, NormalFont,
                COMBO_LIST_HEIGHT);
    addText(ID_txtPackInfo, DrawPoint(LIST_LEFT, PACK_TOP + ROW_HEIGHT + 3), "", COLOR_WHITE, FontStyle{}, NormalFont);
    addText(ID_txtSection, DrawPoint(LIST_LEFT, ROW_TOP + 3), _("Content:"), COLOR_YELLOW, FontStyle{}, NormalFont);
    addComboBox(ID_cbSection, DrawPoint(COMBO_LEFT, ROW_TOP), COMBO_SIZE, TextureColor::Grey, NormalFont,
                COMBO_LIST_HEIGHT);
    using SRT = ctrlTable::SortType;
    addTable(
      ID_tblEntries, DrawPoint(LIST_LEFT, TABLE_TOP), Extent(LIST_WIDTH, CONTENT_BOTTOM - TABLE_TOP),
      TextureColor::Grey, NormalFont,
      ctrlTable::Columns{{_("Graphic"), 180, SRT::String}, {_("Status"), 90, SRT::String}, {"", 0, SRT::Default}});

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
    for(const auto& [frameId, left] :
        {std::make_pair(ID_dpOverview, VIEW_LEFT), std::make_pair(ID_dpOverviewPack, versionLeft)})
    {
        addTextDeepening(frameId, DrawPoint(left, PICTURE_TOP), Extent(PICTURE_WIDTH, OVERVIEW_BOTTOM - PICTURE_TOP),
                         TextureColor::Grey, "", NormalFont, COLOR_YELLOW);
    }
    addText(ID_txtFolder, DrawPoint(VIEW_LEFT, FOLDER_TOP), "", COLOR_WHITE, FontStyle{}, NormalFont)
      ->setMaxWidth(static_cast<unsigned short>(scaleIf(Extent(VIEW_RIGHT - VIEW_LEFT, 0)).x));
    addTextButton(ID_btBack, DrawPoint(300, 560), Extent(200, 22), TextureColor::Red1, _("Back"), NormalFont);
    showView();

    // Folders with an HD package are no classic packs
    for(texturePacks::Pack& pack : texturePacks::findPacks(texturePacks::getDefaultRoots()))
    {
        if(!pack.isHd && texturePacks::hasFiles(pack))
            packs_.push_back(std::move(pack));
    }
    auto* packChoice = getCtrl<ctrlComboBox>(ID_cbPack);
    for(const texturePacks::Pack& pack : packs_)
        packChoice->addItem(pack.name);
    if(packs_.empty())
    {
        getCtrl<ctrlMultiline>(ID_mlInfo)->addString(
          _("No texture packs: each one is a folder in textures/ of the game or of the user data."), COLOR_YELLOW);
        return;
    }
    packChoice->setSelection(0);
    showPack(0);
}

dskTexturePackViewer::~dskTexturePackViewer() = default;

bool dskTexturePackViewer::isOffered()
{
    return graphicsMod::uiTheme::isActive();
}

Rect dskTexturePackViewer::getPictureRect(const unsigned frameId) const
{
    const Rect rect = getCtrl<Window>(frameId)->getDrawRect();
    const auto inset = static_cast<int>(scaleIf(Extent::all(PICTURE_INSET)).x);
    const auto width = static_cast<int>(rect.getSize().x) - 2 * inset;
    const auto height = static_cast<int>(rect.getSize().y) - 2 * inset;
    if(width <= 0 || height <= 0)
        return rect;
    return Rect(rect.left + inset, rect.top + inset, static_cast<unsigned>(width), static_cast<unsigned>(height));
}

void dskTexturePackViewer::drawImpl()
{
    Desktop::drawImpl();
    if(isOverview_)
    {
        drawOverview();
        return;
    }
    if(!entry_ || entry_->images.empty())
        return;
    const av::PackImage& image = entry_->images[imageIdx_];
    for(const auto& [picture, frameId] :
        {std::make_pair(original_, ID_dpOriginal), std::make_pair(inPack_, ID_dpVersion)})
    {
        if(!picture)
            continue;
        if(image.part)
            av::drawPart(*picture, *image.part, getPictureRect(frameId));
        else
            av::drawOriginal(*picture, getPictureRect(frameId), PLAYER_COLORS[0]);
    }
    if(!image.inPack)
        av::drawMissingMark(getPictureRect(ID_dpVersion), MISSING_COLOR);
}

void dskTexturePackViewer::drawOverview()
{
    if(!section_ || section_->entries.empty())
        return;
    // Both frames have the same size: as many columns as make the squares the largest
    const Extent size = getPictureRect(ID_dpOverview).getSize();
    const auto numTextures = static_cast<unsigned>(section_->entries.size());
    unsigned numColumns = 1, cellSize = 0;
    for(unsigned columns = 1; columns <= numTextures; ++columns)
    {
        const unsigned rows = (numTextures + columns - 1u) / columns;
        const unsigned cell = std::min(size.x / columns, size.y / rows);
        if(cell > cellSize)
        {
            cellSize = cell;
            numColumns = columns;
        }
    }
    const unsigned gap = std::max(1u, cellSize / 16u);
    if(cellSize <= 2u * gap)
        return;
    const Extent textureSize = Extent::all(cellSize - 2u * gap);
    for(const unsigned frameId : {ID_dpOverview, ID_dpOverviewPack})
    {
        const Rect area = getPictureRect(frameId);
        const bool isPack = frameId == ID_dpOverviewPack;
        for(unsigned i = 0; i < numTextures; ++i)
        {
            const av::PackEntry& entry = section_->entries[i];
            const Rect cell(Position(area.left + static_cast<int>((i % numColumns) * cellSize + gap),
                                     area.top + static_cast<int>((i / numColumns) * cellSize + gap)),
                            textureSize);
            if(&entry == entry_)
            {
                const Position frame = Position::all(static_cast<int>(gap));
                drawRectangle(Rect(cell.getOrigin() - frame, textureSize + Extent::all(2u * gap)), CHOSEN_COLOR);
            }
            av::PackImage image = entry.images.front();
            if(!isPack)
                image.inPack.reset();
            av::drawTexture(pictures_, image, cell, OVERVIEW_TILES);
            if(isPack && !image.inPack)
                av::drawMissingMark(cell, MISSING_COLOR);
        }
    }
}

void dskTexturePackViewer::msgButtonClick(const unsigned ctrl_id)
{
    switch(ctrl_id)
    {
        case ID_btBack: WINDOWMANAGER.switchTo(std::make_unique<dskReturnToFuture>()); break;
        case ID_btPrevious:
        case ID_btNext:
            if(entry_ && !entry_->images.empty())
            {
                const auto numImages = static_cast<unsigned>(entry_->images.size());
                imageIdx_ = (imageIdx_ + (ctrl_id == ID_btNext ? 1u : numImages - 1u)) % numImages;
                showImage();
            }
            break;
    }
}

void dskTexturePackViewer::msgComboSelectItem(const unsigned ctrl_id, const unsigned selection)
{
    if(ctrl_id == ID_cbPack)
        showPack(selection);
    else if(ctrl_id == ID_cbSection && selection < choices_.size())
    {
        section_ = &sections_[choices_[selection].section];
        isOverview_ = choices_[selection].isOverview;
        fillEntries();
    }
}

void dskTexturePackViewer::msgTableSelectItem(const unsigned ctrl_id, const std::optional<unsigned>& selection)
{
    if(ctrl_id != ID_tblEntries || !section_)
        return;
    entry_ = nullptr;
    if(selection)
    {
        const auto& table = *getCtrl<ctrlTable>(ID_tblEntries);
        const unsigned index = std::stoul(table.getItemText(*selection, ENTRY_COLUMN));
        RTTR_Assert(index < section_->entries.size());
        entry_ = &section_->entries[index];
    }
    imageIdx_ = 0;
    showImage();
}

void dskTexturePackViewer::showPack(const unsigned index)
{
    RTTR_Assert(index < packs_.size());
    const texturePacks::Pack& pack = packs_[index];
    const av::PackInfo info = av::readInfo(pack);
    getCtrl<ctrlText>(ID_txtPackInfo)
      ->setText(helpers::format(_("Origin: %1% | Author: %2% | License: %3%"), orUnknown(info.origin),
                                orUnknown(info.author), orUnknown(info.license)));
    getCtrl<ctrlText>(ID_txtVersion)->setText(pack.name);
    getCtrl<ctrlText>(ID_txtFolder)->setText(helpers::format(_("Folder: %1%"), pack.dir.string()));

    section_ = nullptr;
    entry_ = nullptr;
    isOverview_ = false;
    sections_.clear();
    choices_.clear();
    WorldDescription world;
    if(GameDataLoader(world).load())
        sections_ = av::listContents(pack, world, pictures_);
    auto* sectionChoice = getCtrl<ctrlComboBox>(ID_cbSection);
    sectionChoice->deleteAllItems();
    for(unsigned i = 0; i < sections_.size(); i++)
    {
        const av::PackSection& section = sections_[i];
        const std::string landscape = graphicsMod::landscapeChoice::getLandscapeName(section.landscape);
        // The overview of the landscape first
        if(section.kind == av::PackSectionKind::Terrain)
        {
            choices_.push_back(ContentChoice{i, true});
            sectionChoice->addItem(helpers::format("%1%: %2%", landscape, _("overview")));
        }
        choices_.push_back(ContentChoice{i, false});
        sectionChoice->addItem(helpers::format("%1%: %2%", landscape, _(getKindName(section.kind))));
    }
    if(!choices_.empty())
    {
        sectionChoice->setSelection(0);
        section_ = &sections_[choices_.front().section];
        isOverview_ = choices_.front().isOverview;
    }
    fillEntries();
}

void dskTexturePackViewer::fillEntries()
{
    auto* table = getCtrl<ctrlTable>(ID_tblEntries);
    table->deleteAllItems();
    entry_ = nullptr;
    if(section_)
    {
        for(unsigned i = 0; i < section_->entries.size(); i++)
        {
            const av::PackEntry& entry = section_->entries[i];
            table->addRow({entry.name, entry.isInPack() ? _("in pack") : _("not in pack"), std::to_string(i)});
        }
        if(!section_->entries.empty())
            table->setSelection(0);
    }
    showView();
    showImage();
}

void dskTexturePackViewer::showView()
{
    for(const unsigned id : {ID_dpOriginal, ID_dpVersion, ID_btPrevious, ID_txtImage, ID_btNext, ID_mlInfo})
        getCtrl<Window>(id)->setVisible(!isOverview_);
    for(const unsigned id : {ID_dpOverview, ID_dpOverviewPack, ID_txtFolder})
        getCtrl<Window>(id)->setVisible(isOverview_);
}

void dskTexturePackViewer::showImage()
{
    original_ = nullptr;
    inPack_ = nullptr;
    auto* info = getCtrl<ctrlMultiline>(ID_mlInfo);
    info->clear();
    getCtrl<ctrlText>(ID_txtImage)->setText("");
    getCtrl<ctrlTextDeepening>(ID_dpVersion)->setText("");
    if(!entry_ || entry_->images.empty())
        return;
    RTTR_Assert(imageIdx_ < entry_->images.size());
    const av::PackImage& image = entry_->images[imageIdx_];
    original_ = pictures_.getOriginal(image.original);
    getCtrl<ctrlText>(ID_txtImage)
      ->setText(helpers::format(_("Image %1% of %2%"), imageIdx_ + 1, entry_->images.size()));
    info->addString(helpers::format(_("Graphic: %1%, %2%"), entry_->name, getImageName(image.original)), COLOR_YELLOW);
    if(!image.inPack)
    {
        getCtrl<ctrlTextDeepening>(ID_dpVersion)->setText(_("not in pack"));
        info->addString(_("The pack does not have it: the game shows the original."), COLOR_WHITE);
        return;
    }
    inPack_ = pictures_.getFromFile(*image.inPack);
    info->addString(helpers::format(_("In the pack: %1%"), getImageName(*image.inPack)), COLOR_WHITE);
    if(!inPack_)
        info->addString(_("The pack has it, but it cannot be read."), MISSING_COLOR);
}
