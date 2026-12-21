// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiLoadPage.h"
#include "Loader.h"
#include "PreviewMinimap.h"
#include "RTTR_Assert.h"
#include "Savegame.h"
#include "UiFont.h"
#include "UiMapPage.h"
#include "UiMenuTree.h"
#include "UiTable.h"
#include "UiTheme.h"
#include "UiTokens.h"
#include "controls/ctrlImageButton.h"
#include "controls/ctrlTable.h"
#include "controls/ctrlText.h"
#include "drivers/VideoDriverWrapper.h"
#include "helpers/toString.h"
#include "ingameWindows/IngameWindow.h"
#include "ogl/FontStyle.h"
#include "ogl/glFont.h"
#include "libsiedler2/Archiv.h"
#include "libsiedler2/ArchivItem_Map.h"
#include "libsiedler2/ArchivItem_Map_Header.h"
#include "libsiedler2/prototypen.h"
#include "s25util/utf8.h"
#include <algorithm>
#include <cmath>
#include <mygettext/mygettext.h>

namespace graphicsMod::uiLoadPage {

namespace {
    namespace tok = uiTokens;
    using uiPainter::RectF;
    using namespace uiSettingsPage::design;

    /// Measures in units of the interface. The window of RttR has a content of about 700 x 360 units with a table of
    /// 660 units; the preview column is added at its right.
    constexpr unsigned SCREEN_MARGIN = 16;
    constexpr float PADDING = 20.f;
    constexpr float TOP_GAP = 6.f;
    constexpr float TABLE_WIDTH = 660.f;
    constexpr float PREVIEW_WIDTH = 300.f;
    constexpr float COLUMN_GAP = 30.f;
    /// On narrow screens the preview takes at most this part of the width of the two columns
    constexpr float PREVIEW_PART = 0.36f;
    constexpr float MIN_CONTENT_HEIGHT = 360.f;
    /// Room around the picture for its frame (uiSettingsPage::drawPlateFrame)
    constexpr float PLATE_ROOM = 10.f;
    constexpr float MAP_NAME_GAP = 8.f;
    constexpr float FACT_GAP = 4.f;
    /// Players, game time, saved and the map file, whose path may take a second line
    constexpr unsigned NUM_FACT_LINES = 5;
    constexpr float BUTTON_GAP = 12.f;
    /// The line with the folder of the saved games above the input of the file name
    constexpr float FOLDER_LINES = 1.4f;
    /// The picture of the button is drawn fully transparent, the page draws a symbol and a text on it
    constexpr unsigned INVISIBLE = 0x00FFFFFF;
    /// Saved games whose map pictures are kept
    constexpr unsigned CACHE_CAPACITY = 4;

    DrawPoint toPoint(const float x, const float y)
    {
        return DrawPoint(static_cast<int>(std::round(x)), static_cast<int>(std::round(y)));
    }

    Rect toRect(const RectF& rect)
    {
        const DrawPoint origin = toPoint(rect.left, rect.top);
        return Rect(origin, Extent(static_cast<unsigned>(std::max(0.f, std::round(rect.right) - origin.x)),
                                   static_cast<unsigned>(std::max(0.f, std::round(rect.bottom) - origin.y))));
    }

    RectF movedBy(const RectF& rect, const float x, const float y)
    {
        return RectF(rect.left + x, rect.top + y, rect.right + x, rect.bottom + y);
    }

    /// Place of a window of this size in the middle of the screen (as IngameWindow::moveToCenter)
    DrawPoint getMiddlePos(const Extent& size) { return DrawPoint(VIDEODRIVER.getRenderSize() - size) / 2; }

    RectF getScreen()
    {
        const Extent size = VIDEODRIVER.getRenderSize();
        return RectF(0.f, 0.f, static_cast<float>(size.x), static_cast<float>(size.y));
    }
} // namespace

bool isShown()
{
    return uiSettingsPage::isShown();
}

std::vector<MapFile> readMapFiles(const std::vector<boost::filesystem::path>& files)
{
    std::vector<MapFile> maps;
    for(const boost::filesystem::path& file : files)
    {
        libsiedler2::Archiv archive;
        if(libsiedler2::loader::loadMAP(file, archive, true) != 0)
            continue;
        if(const auto* map = dynamic_cast<const libsiedler2::ArchivItem_Map*>(archive[0]))
        {
            const libsiedler2::ArchivItem_Map_Header& header = map->getHeader();
            maps.push_back(MapFile{file.string(), s25util::ansiToUTF8(header.getName()), header.getNumPlayers()});
        }
    }
    return maps;
}

const std::vector<MapFile>& getMapFiles(const std::function<std::vector<boost::filesystem::path>()>& listMapFiles)
{
    static std::optional<std::vector<MapFile>> maps;
    if(!maps)
        maps = readMapFiles(listMapFiles());
    return *maps;
}

std::string normalizeMapName(const std::string& name)
{
    std::string result;
    bool pendingSpace = false;
    for(const char c : name)
    {
        const auto byte = static_cast<unsigned char>(c);
        // Control characters and white space separate words, a trailing zero byte of a short string is dropped
        if(byte <= ' ')
        {
            pendingSpace = !result.empty();
            continue;
        }
        if(pendingSpace)
            result += ' ';
        pendingSpace = false;
        result += (byte >= 'A' && byte <= 'Z') ? static_cast<char>(byte - 'A' + 'a') : c;
    }
    return result;
}

std::optional<std::string> findMapFile(const std::vector<MapFile>& maps, const std::string& name,
                                       const unsigned numPlayers)
{
    const std::string wanted = normalizeMapName(name);
    if(wanted.empty())
        return std::nullopt;
    // The first map of the name with the same number of players, else the first map of the name: the maps of a name
    // differ in the number of players only if the map was edited, and its picture still tells which one it was
    const MapFile* sameName = nullptr;
    for(const MapFile& map : maps)
    {
        if(normalizeMapName(map.name) != wanted)
            continue;
        if(map.numPlayers == numPlayers)
            return map.path;
        if(!sameName)
            sameName = &map;
    }
    if(sameName)
        return sameName->path;
    return std::nullopt;
}

Geometry::Geometry(const RectF& visible, const Extent& room, const float lineHeight)
    : lineHeight_(lineHeight), page_(visible, lineHeight)
{
    const float roomWidth = static_cast<float>(room.x);
    const float columns =
      std::min(roomWidth, 2.f * PADDING + TABLE_WIDTH + COLUMN_GAP + PREVIEW_WIDTH) - 2.f * PADDING - COLUMN_GAP;
    previewWidth_ = std::min(PREVIEW_WIDTH, PREVIEW_PART * columns);
    width_ = columns + 2.f * PADDING + COLUMN_GAP;
    const float pictureTop = getHeadingTop() + page_.getHeadingHeight() + PLATE_ROOM;
    const float needed = pictureTop + previewWidth_ * MAP_PREVIEW_ASPECT + getColumnRest();
    height_ = std::min(std::max(needed, MIN_CONTENT_HEIGHT), static_cast<float>(room.y));
    // A low screen makes the picture smaller, it keeps its aspect
    pictureHeight_ =
      std::max(0.f, std::min(previewWidth_ * MAP_PREVIEW_ASPECT, height_ - pictureTop - getColumnRest()));
}

Extent Geometry::getContentSize() const
{
    return Extent(static_cast<unsigned>(std::ceil(width_)), static_cast<unsigned>(std::ceil(height_)));
}

float Geometry::getControlHeight() const
{
    return std::max(BUTTON_HEIGHT * page_.getScale(), CONTROL_LINES * lineHeight_);
}

float Geometry::getColumnRest() const
{
    return PLATE_ROOM + MAP_NAME_GAP + getMapNameSize() + FACT_GAP
           + static_cast<float>(NUM_FACT_LINES) * getFactHeight() + BUTTON_GAP + getControlHeight() + PADDING;
}

float Geometry::getHeadingTop() const
{
    return TOP_GAP;
}

RectF Geometry::getFileName() const
{
    const float top = height_ - PADDING - getControlHeight();
    return RectF(PADDING, top, getPreviewLeft() - COLUMN_GAP, top + getControlHeight());
}

RectF Geometry::getTable() const
{
    const float bottom = getFileName().top - FOLDER_LINES * lineHeight_;
    return RectF(PADDING, getHeadingTop() + page_.getHeadingHeight(), getPreviewLeft() - COLUMN_GAP, bottom);
}

float Geometry::getFolderMiddle() const
{
    return getFileName().top - FOLDER_LINES * lineHeight_ / 2.f;
}

float Geometry::getPreviewLeft() const
{
    return getPreviewRight() - previewWidth_;
}

float Geometry::getPreviewRight() const
{
    return width_ - PADDING;
}

RectF Geometry::getPreview() const
{
    const float top = getHeadingTop() + page_.getHeadingHeight() + PLATE_ROOM;
    const float width = pictureHeight_ / MAP_PREVIEW_ASPECT;
    const float left = getPreviewLeft() + (previewWidth_ - width) / 2.f;
    return RectF(left, top, left + width, top + pictureHeight_);
}

float Geometry::getMapNameSize() const
{
    return std::max(MAP_NAME_HEIGHT * page_.getScale(), MAP_NAME_LINES * lineHeight_);
}

float Geometry::getMapNameTop() const
{
    return getPreview().bottom + PLATE_ROOM + MAP_NAME_GAP;
}

float Geometry::getFactHeight() const
{
    return FACT_LINES * lineHeight_;
}

float Geometry::getFactTop() const
{
    return getMapNameTop() + getMapNameSize() + FACT_GAP;
}

RectF Geometry::getLoadButton() const
{
    const RectF fileName = getFileName();
    return RectF(getPreviewLeft(), fileName.top, getPreviewRight(), fileName.bottom);
}

Page::Page(IngameWindow& window, const unsigned id, const Extent& contentOffset, Controls controls)
    : Window(&window, id, DrawPoint(0, 0)), window_(window), contentOffset_(contentOffset),
      controls_(std::move(controls)), placements_(window), pictures_(CACHE_CAPACITY)
{
    RTTR_Assert(controls_.table && controls_.folder && controls_.fileName && controls_.load);
    RTTR_Assert(controls_.listMapFiles);
}

Page::~Page() = default;

Geometry Page::getGeometry() const
{
    const RectF screen = getScreen();
    // Room of the content: the screen without a margin and the borders of the window
    const Extent borders = window_.getFullSize() - window_.getIwSize() + Extent::all(2u * SCREEN_MARGIN);
    const Extent size(static_cast<unsigned>(screen.right), static_cast<unsigned>(screen.bottom));
    return Geometry(screen, elMax(size, borders) - borders, uiSettingsPage::getControlLineHeight());
}

PointF Page::getContentOrigin() const
{
    return PointF(window_.getDrawPos() + DrawPoint(contentOffset_));
}

void Page::msgPaintBefore()
{
    if(!isShown())
    {
        restore();
        return;
    }
    place();
    follow();
}

void Page::place()
{
    const Extent screen = VIDEODRIVER.getRenderSize();
    if(isPlaced_ && screen == placedScreen_)
        return;
    restore();
    originalSize_ = window_.getIwSize();
    const Geometry geometry = getGeometry();
    // The window grows to the right and stays on the screen; a window in the middle stays there. The new place is
    // the last place of the window, which is then not in the middle, so it does not wander when opened again.
    const bool isInMiddle = window_.getPos() == getMiddlePos(window_.getSize());
    window_.setIwSize(geometry.getContentSize());
    if(isInMiddle)
        window_.setPos(getMiddlePos(window_.getSize()), false);

    const auto inWindow = [this](const RectF& rect) {
        return movedBy(rect, static_cast<float>(contentOffset_.x), static_cast<float>(contentOffset_.y));
    };
    placements_.setPlace(*controls_.table, inWindow(geometry.getTable()));
    placements_.setPlace(*controls_.fileName, inWindow(geometry.getFileName()));
    placements_.setPlace(*controls_.load, inWindow(geometry.getLoadButton()));
    placements_.save(*controls_.folder);
    controls_.folder->setVisible(false);
    originalModulation_ = controls_.load->getModulationColor();
    controls_.load->setModulationColor(INVISIBLE);
    placedScreen_ = screen;
    isPlaced_ = true;
}

void Page::restore()
{
    if(!isPlaced_)
        return;
    placements_.restore();
    controls_.load->setModulationColor(originalModulation_);
    window_.setIwSize(originalSize_);
    isPlaced_ = false;
}

void Page::follow()
{
    const auto& selection = controls_.table->getSelection();
    const std::string path =
      selection ? controls_.table->getItemText(*selection, controls_.columns.path) : std::string();
    if(path == chosen_.savePath)
        return;
    chosen_ = Chosen{path, 0, std::nullopt};
    if(path.empty())
        return;
    // The settings hold every place of the map, also the closed ones: as many as the map has players
    Savegame save;
    if(!save.load(path, SaveGameDataToLoad::HeaderAndSettings))
        return;
    chosen_.numPlayers = static_cast<unsigned>(save.getPlayerNames().size());
    chosen_.mapFile = findMapFile(getMapFiles(controls_.listMapFiles), save.getMapName(), save.getNumPlayers());
}

void Page::drawImpl()
{
    if(!isPlaced_ || !NormalFont)
        return;
    const Geometry geometry = getGeometry();
    const PointF origin = getContentOrigin();
    const float alpha = uiTheme::getEntranceAlpha();
    const RectF table = movedBy(geometry.getTable(), origin.x, origin.y);
    const float headingTop = geometry.getHeadingTop() + origin.y;
    uiSettingsPage::drawHeading(geometry.getPage(), table.left, table.right, headingTop, _("Saved games"));
    uiSettingsPage::drawHeading(geometry.getPage(), geometry.getPreviewLeft() + origin.x,
                                geometry.getPreviewRight() + origin.x, headingTop, _("Preview"));
    const std::string folder =
      uiMapPage::getShownPath(controls_.folder->getText(), controls_.gameFolder, controls_.userFolder);
    uiTable::drawFineText(*NormalFont, toPoint(table.left, geometry.getFolderMiddle() + origin.y), folder,
                          FontStyle::LEFT | FontStyle::VCENTER, tok::toArgb(tok::withAlpha(tok::TEXT_QUIET, alpha)),
                          table.getWidth());
    drawPreview(geometry, origin);
    uiSettingsPage::drawSymbolButton(geometry.getPage(), getScreen(), *controls_.load, uiMenuTree::Symbol::Scroll,
                                     _("Load game"));
}

void Page::drawPreview(const Geometry& geometry, const PointF& origin)
{
    const float alpha = uiTheme::getEntranceAlpha();
    const RectF place = movedBy(geometry.getPreview(), origin.x, origin.y);
    PreviewMinimap* picture = chosen_.mapFile ? pictures_.make(*chosen_.mapFile) : nullptr;
    const std::optional<RectF> drawn = picture ? uiMapGallery::drawPicture(*picture, place) : std::nullopt;
    uiSettingsPage::drawPlateFrame(geometry.getPage(), drawn.value_or(place));
    const auto& selection = controls_.table->getSelection();
    if(!selection)
        return;
    const auto lineHeight = static_cast<float>(NormalFont->getHeight());
    if(!drawn)
    {
        // A quiet place holder: the symbol of a map and why there is no picture
        const float middleX = (place.left + place.right) / 2.f;
        const float middleY = (place.top + place.bottom) / 2.f;
        const tok::Rgba quiet = tok::withAlpha(tok::TEXT_QUIET, alpha);
        uiMenuTree::drawSymbol(uiMenuTree::Symbol::Map, getScreen(), middleX, middleY - lineHeight, quiet);
        uiTable::drawFineText(*NormalFont, toPoint(middleX, middleY + lineHeight), _("No map file of this name"),
                              FontStyle::CENTER | FontStyle::VCENTER, tok::toArgb(quiet), place.getWidth());
    }
    const float left = geometry.getPreviewLeft() + origin.x;
    const ctrlTable& table = *controls_.table;
    uiTheme::drawLabel(uiFont::Face::Title, geometry.getMapNameSize(),
                       toPoint(left, geometry.getMapNameTop() + origin.y),
                       table.getItemText(*selection, controls_.columns.map), FontStyle::LEFT | FontStyle::TOP,
                       tok::toArgb(tok::withAlpha(tok::TEXT, alpha)));
    std::vector<std::pair<std::string, std::string>> facts;
    if(chosen_.numPlayers > 0)
        facts.emplace_back(_("Players"), helpers::toString(chosen_.numPlayers));
    facts.emplace_back(_("Game Time"), table.getItemText(*selection, controls_.columns.gameTime));
    facts.emplace_back(_("Saved"), table.getItemText(*selection, controls_.columns.time));
    if(chosen_.mapFile)
        facts.emplace_back(_("Map file"),
                           uiMapPage::getShownPath(*chosen_.mapFile, controls_.gameFolder, controls_.userFolder));
    uiMapPage::drawFacts(facts, left, geometry.getPreviewRight() + origin.x, geometry.getFactTop() + origin.y,
                         geometry.getFactHeight(), LABEL_GAP * geometry.getPage().getScale());
}

} // namespace graphicsMod::uiLoadPage
