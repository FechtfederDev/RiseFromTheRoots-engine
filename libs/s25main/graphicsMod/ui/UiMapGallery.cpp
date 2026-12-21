// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiMapGallery.h"
#include "CollisionDetection.h"
#include "Loader.h"
#include "UiMenuTree.h"
#include "UiMenuTreeControls.h"
#include "UiTable.h"
#include "UiTheme.h"
#include "UiTokens.h"
#include "controls/ctrlTable.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/Register.h"
#include "ogl/FontStyle.h"
#include "ogl/glFont.h"
#include "gameData/MinimapConsts.h"
#include "libsiedler2/Archiv.h"
#include "libsiedler2/ArchivItem_Map.h"
#include "libsiedler2/prototypen.h"
#include <boost/filesystem/operations.hpp>
#include <boost/pointer_cast.hpp>
#include <algorithm>
#include <cmath>
#include <optional>
#include <tuple>

namespace graphicsMod::uiMapGallery {

namespace {
    namespace tok = uiTokens;
    using uiPainter::RectF;

    /// A tile is at least this many lines of the text wide, so that its name stays legible
    constexpr float MIN_TILE_LINES = 9.f;
    /// Gap between the tiles and inside a tile around its picture, in lines of the text
    constexpr float GAP_LINES = 0.6f;
    constexpr float PAD_LINES = 0.35f;
    /// The picture of a tile has the aspect of the preview of the selection, below it two lines of text
    constexpr float PICTURE_ASPECT = 388.f / 448.f;
    constexpr float TEXT_LINES = 2.4f;
    /// Middle of the name below the picture and of the facts below the name, in lines of the text
    constexpr float NAME_MIDDLE_LINES = 0.75f;
    constexpr float FACTS_BELOW_NAME_LINES = 1.05f;
    /// On a low screen the pictures get smaller, down to this many lines of the text, so that two rows fit
    constexpr float MIN_PICTURE_LINES = 5.f;
    /// Pictures kept for scrolling back and forth, and pictures made in one frame (each reads a map file)
    constexpr unsigned CACHE_CAPACITY = 48;
    constexpr unsigned NEW_PICTURES_PER_FRAME = 2;
    /// The strip with the bar of the scroll position is as wide as the scroll bar of a table, which takes its clicks;
    /// its handle catches a finger over at least a line of the text
    constexpr float SCROLL_STRIP_WIDTH = 20.f;
    constexpr float MIN_HANDLE_LINES = 1.f;

    /// Separates the players and the size below the name: a middle dot with spaces
    constexpr const char* MIDDLE_DOT = " \u00B7 ";

    constexpr tok::Rgba BRONZE_LIGHT(0xd8, 0xb7, 0x80, 0xff);
    constexpr float CHOSEN_ALPHA = 0.16f;
    constexpr float EDGE_ALPHA = 0.25f;
    constexpr float SYMBOL_OFF_ALPHA = 0.45f;

    RectF moved(const RectF& rect, const DrawPoint& by)
    {
        const auto x = static_cast<float>(by.x);
        const auto y = static_cast<float>(by.y);
        return RectF(rect.left + x, rect.top + y, rect.right + x, rect.bottom + y);
    }

    Rect toRect(const RectF& rect)
    {
        const auto left = static_cast<int>(std::round(rect.left));
        const auto top = static_cast<int>(std::round(rect.top));
        return Rect(DrawPoint(left, top),
                    Extent(static_cast<unsigned>(std::max(0, static_cast<int>(rect.right) - left)),
                           static_cast<unsigned>(std::max(0, static_cast<int>(rect.bottom) - top))));
    }

    bool contains(const RectF& rect, const Position& pos) { return isPointInRect(pos, toRect(rect)); }
} // namespace

bool isChosen()
{
    return reg::value(reg::Key::ui_map_gallery) != 0;
}

void choose(const bool isGallery)
{
    reg::set(reg::Key::ui_map_gallery, isGallery ? 1 : 0);
}

Layout::Layout(const RectF& area, const float lineHeight) : area_(area), lineHeight_(lineHeight)
{
    const float gap = GAP_LINES * lineHeight;
    numColumns_ = std::max(1u, static_cast<unsigned>((area.getWidth() + gap) / (MIN_TILE_LINES * lineHeight + gap)));
    tileWidth_ = (area.getWidth() - gap * static_cast<float>(numColumns_ - 1u)) / static_cast<float>(numColumns_);
    const float pad = PAD_LINES * lineHeight;
    const float text = 2.f * pad + TEXT_LINES * lineHeight;
    const float fullHeight = (tileWidth_ - 2.f * pad) * PICTURE_ASPECT + text;
    const float minHeight = std::min(fullHeight, MIN_PICTURE_LINES * lineHeight + text);
    numRows_ = std::max(1u, static_cast<unsigned>((area.getHeight() + gap) / (minHeight + gap)));
    tileHeight_ =
      std::max(minHeight, std::min(fullHeight, (area.getHeight() + gap) / static_cast<float>(numRows_) - gap));
}

unsigned Layout::getNumVisibleRows() const
{
    return numRows_;
}

RectF Layout::getTile(const unsigned visibleIndex) const
{
    const float gap = GAP_LINES * lineHeight_;
    const unsigned column = visibleIndex % numColumns_;
    const unsigned row = visibleIndex / numColumns_;
    const float left = area_.left + static_cast<float>(column) * (tileWidth_ + gap);
    const float top = area_.top + static_cast<float>(row) * (tileHeight_ + gap);
    return RectF(left, top, left + tileWidth_, top + tileHeight_);
}

RectF Layout::getPicture(const RectF& tile) const
{
    const float pad = PAD_LINES * lineHeight_;
    const float textTop = tile.bottom - pad - TEXT_LINES * lineHeight_;
    return RectF(tile.left + pad, tile.top + pad, tile.right - pad, std::max(tile.top + pad, textTop));
}

float Layout::getNameMiddle(const RectF& tile) const
{
    return getPicture(tile).bottom + (NAME_MIDDLE_LINES * lineHeight_);
}

float Layout::getFactsMiddle(const RectF& tile) const
{
    return getNameMiddle(tile) + (FACTS_BELOW_NAME_LINES * lineHeight_);
}

MapPicture::MapPicture(const libsiedler2::ArchivItem_Map& map) : original(&map)
{
    detailed.setMap(&map);
}

PictureCache::PictureCache(const unsigned capacity) : capacity_(capacity) {}

PictureCache::~PictureCache() = default;

PictureCache::Stamp PictureCache::getStamp(const std::string& path)
{
    boost::system::error_code ec;
    const std::time_t time = boost::filesystem::last_write_time(path, ec);
    const uintmax_t size = boost::filesystem::file_size(path, ec);
    return {time, size};
}

PictureCache::Entry* PictureCache::findEntry(const std::string& path)
{
    const auto it =
      std::find_if(pictures_.begin(), pictures_.end(), [&path](const Entry& entry) { return entry.path == path; });
    if(it == pictures_.end())
        return nullptr;
    if(it->stamp != getStamp(path))
    {
        pictures_.erase(it);
        return nullptr;
    }
    pictures_.splice(pictures_.begin(), pictures_, it);
    return &pictures_.front();
}

MapPicture* PictureCache::find(const std::string& path)
{
    const Entry* entry = findEntry(path);
    return entry ? entry->picture.get() : nullptr;
}

MapPicture* PictureCache::make(const std::string& path)
{
    if(const Entry* entry = findEntry(path))
        return entry->picture.get();
    // (before the file is read: one written meanwhile is read again)
    const Stamp stamp = getStamp(path);
    std::unique_ptr<MapPicture> picture;
    libsiedler2::Archiv archive;
    if(libsiedler2::loader::loadMAP(path, archive) == 0)
    {
        if(const auto* map = dynamic_cast<const libsiedler2::ArchivItem_Map*>(archive[0]))
            picture = std::make_unique<MapPicture>(*map);
    }
    pictures_.push_front(Entry{path, stamp, std::move(picture)});
    if(pictures_.size() > capacity_)
        pictures_.pop_back();
    return pictures_.front().picture.get();
}

unsigned PictureCache::updatePaintings()
{
    unsigned numPaintings = 0;
    for(auto& entry : pictures_)
    {
        if(!entry.picture)
            continue;
        entry.picture->detailed.update(false);
        if(entry.picture->detailed.isPainting())
            ++numPaintings;
    }
    return numPaintings;
}

Gallery::Gallery(Window* parent, const unsigned id, ctrlTable& table, const Columns columns)
    : Window(parent, id, DrawPoint(0, 0)), table_(table), columns_(columns), pictures_(CACHE_CAPACITY)
{
    setVisible(false);
}

Gallery::~Gallery() = default;

void Gallery::place(const RectF& area, const RectF& symbols)
{
    area_ = area;
    symbols_ = symbols;
    const RectF all(std::min(area.left, symbols.left), std::min(area.top, symbols.top),
                    std::max(area.right, symbols.right), std::max(area.bottom, symbols.bottom));
    const Rect rect = toRect(all);
    setPos(rect.getOrigin());
    resize(rect.getSize());
    setVisible(true);
    table_.setVisible(!isChosen());
    isPlaced_ = true;
    // Another category of maps or size of the window may have fewer rows than were scrolled
    scroll(0);
}

void Gallery::hide()
{
    drag_.reset();
    setVisible(false);
    setPos(DrawPoint(0, 0));
    resize(Extent(0, 0));
    isPlaced_ = false;
}

RectF Gallery::getArea() const
{
    return moved(area_, getParent()->getDrawPos());
}

Layout Gallery::getLayout() const
{
    const RectF area = getArea();
    // The tiles end a gap short of the scroll bar
    const float tilesRight = area.right - SCROLL_STRIP_WIDTH - static_cast<float>(uiTable::SCROLL_TABLE_GAP);
    const RectF tiles(area.left, area.top, std::max(area.left, tilesRight), area.bottom);
    return Layout(tiles, NormalFont ? static_cast<float>(NormalFont->getHeight()) : 1.f);
}

unsigned Gallery::getNumTileRows(const Layout& layout) const
{
    const unsigned columns = layout.getNumColumns();
    return (table_.getNumRows() + columns - 1u) / columns;
}

RectF Gallery::getScrollBar() const
{
    const RectF area = getArea();
    const Layout layout = getLayout();
    const RectF lastRow = layout.getTile((layout.getNumVisibleRows() - 1u) * layout.getNumColumns());
    return RectF(std::max(area.left, area.right - SCROLL_STRIP_WIDTH), area.top, area.right,
                 std::min(area.bottom, lastRow.bottom));
}

float Gallery::getButtonHeight() const
{
    return SCROLL_STRIP_WIDTH;
}

float Gallery::getTilesRight() const
{
    const Layout layout = getLayout();
    return layout.getTile(layout.getNumColumns() - 1u).right;
}

RectF Gallery::getScrollStrip() const
{
    return uiTable::getScrollTrack(getScrollBar(), getButtonHeight());
}

std::optional<RectF> Gallery::getScrollHandle() const
{
    const Layout layout = getLayout();
    const unsigned numTileRows = getNumTileRows(layout);
    if(numTileRows <= layout.getNumVisibleRows())
        return std::nullopt;
    return uiTable::getScrollHandle(getScrollStrip(), numTileRows, layout.getNumVisibleRows(),
                                    firstRow_ / layout.getNumColumns());
}

std::pair<RectF, RectF> Gallery::getSymbols() const
{
    const RectF all = moved(symbols_, getParent()->getDrawPos());
    const float middle = (all.left + all.right) / 2.f;
    return {RectF(all.left, all.top, middle, all.bottom), RectF(middle, all.top, all.right, all.bottom)};
}

std::optional<unsigned> Gallery::getRowAt(const Position& pos) const
{
    const Layout layout = getLayout();
    const unsigned numTiles = layout.getNumVisibleRows() * layout.getNumColumns();
    for(unsigned i = 0; i < numTiles && firstRow_ + i < table_.getNumRows(); ++i)
    {
        if(contains(layout.getTile(i), pos))
            return firstRow_ + i;
    }
    return std::nullopt;
}

bool Gallery::msgLeftDown(const MouseCoords& mc)
{
    const auto [tableSymbol, gallerySymbol] = getSymbols();
    if(contains(tableSymbol, mc.pos) || contains(gallerySymbol, mc.pos))
    {
        choose(contains(gallerySymbol, mc.pos));
        table_.setVisible(!isChosen());
        return true;
    }
    if(!isChosen() || !contains(getArea(), mc.pos))
        return false;
    if(contains(getScrollBar(), mc.pos))
        clickScrollStrip(mc.pos);
    else if(const std::optional<unsigned> row = getRowAt(mc.pos))
        table_.setSelection(*row);
    return true;
}

void Gallery::clickScrollStrip(const Position& pos)
{
    const std::optional<RectF> handle = getScrollHandle();
    if(!handle)
        return;
    const RectF bar = getScrollBar();
    const auto clickY = static_cast<float>(pos.y);
    if(bar.getHeight() >= 2.f * getButtonHeight()
       && (clickY < bar.top + getButtonHeight() || clickY >= bar.bottom - getButtonHeight()))
    {
        // An arrow: one row at the press, then again and again while it is held
        const int direction = clickY < bar.top + getButtonHeight() ? -1 : 1;
        hold_.press(direction, VIDEODRIVER.getTickCount());
        scroll(direction);
        return;
    }
    const Layout layout = getLayout();
    const float lineHeight = NormalFont ? static_cast<float>(NormalFont->getHeight()) : 1.f;
    const float middle = (handle->top + handle->bottom) / 2.f;
    const float half = std::max(handle->getHeight(), MIN_HANDLE_LINES * lineHeight) / 2.f;
    const auto y = static_cast<float>(pos.y);
    const int step = static_cast<int>(std::max(1u, layout.getNumVisibleRows() / 2u));
    if(y < middle - half)
        scroll(-step);
    else if(y > middle + half)
        scroll(step);
    else
        drag_.emplace(pos.y, firstRow_ / layout.getNumColumns());
}

bool Gallery::msgMouseMove(const MouseCoords& mc)
{
    if(!drag_)
        return false;
    if(!isChosen())
    {
        drag_.reset();
        return false;
    }
    // The handle follows the mouse: the strip stands for all rows of tiles
    const float height = getScrollStrip().getHeight();
    if(height <= 0.f)
        return true;
    const auto moved = static_cast<float>(mc.pos.y - drag_->first);
    const auto rows = static_cast<int>(std::round(moved / height * static_cast<float>(getNumTileRows(getLayout()))));
    scrollTo(static_cast<int>(drag_->second) + rows);
    return true;
}

void Gallery::tick()
{
    if(const int direction = hold_.poll(VIDEODRIVER.getTickCount(), VIDEODRIVER.isLeftDown()))
        scroll(direction);
}

bool Gallery::msgLeftUp(const MouseCoords& mc)
{
    hold_.release();
    if(drag_)
    {
        drag_.reset();
        return true;
    }
    if(!isChosen() || !mc.dbl_click || !contains(getArea(), mc.pos))
        return false;
    // A double click on the chosen map starts it, as in the table
    const std::optional<unsigned> row = getRowAt(mc.pos);
    if(row && table_.getSelection() == row)
        getParent()->msgTableChooseItem(table_.getID(), *row);
    return true;
}

bool Gallery::msgWheelUp(const MouseCoords& mc)
{
    if(!isChosen() || !contains(getArea(), mc.pos))
        return false;
    scroll(-1);
    return true;
}

bool Gallery::msgWheelDown(const MouseCoords& mc)
{
    if(!isChosen() || !contains(getArea(), mc.pos))
        return false;
    scroll(1);
    return true;
}

void Gallery::scroll(const int rows)
{
    scrollTo(static_cast<int>(firstRow_ / getLayout().getNumColumns()) + rows);
}

void Gallery::scrollTo(const int tileRow)
{
    const Layout layout = getLayout();
    const unsigned numTileRows = getNumTileRows(layout);
    const unsigned lastFirst = numTileRows > layout.getNumVisibleRows() ? numTileRows - layout.getNumVisibleRows() : 0u;
    firstRow_ = static_cast<unsigned>(std::clamp(tileRow, 0, static_cast<int>(lastFirst))) * layout.getNumColumns();
}

void Gallery::followSelection()
{
    const std::optional<unsigned>& selection = table_.getSelection();
    if(selection == followed_)
        return;
    followed_ = selection;
    const Layout layout = getLayout();
    const unsigned columns = layout.getNumColumns();
    const unsigned visible = layout.getNumVisibleRows() * columns;
    if(firstRow_ >= table_.getNumRows())
        firstRow_ = 0;
    if(!selection)
        return;
    if(*selection < firstRow_)
        firstRow_ = *selection / columns * columns;
    else if(*selection >= firstRow_ + visible)
        firstRow_ = (*selection / columns + 1u - layout.getNumVisibleRows()) * columns;
}

void Gallery::drawImpl()
{
    if(!isPlaced_ || !NormalFont)
        return;
    drawSymbols();
    if(!isChosen())
        return;
    tick();
    followSelection();
    const float alpha = uiTheme::getEntranceAlpha();
    const Layout layout = getLayout();
    const unsigned numTiles = layout.getNumVisibleRows() * layout.getNumColumns();
    unsigned numNew = 0;
    unsigned numPaintings = pictures_.updatePaintings();
    for(unsigned i = 0; i < numTiles && firstRow_ + i < table_.getNumRows(); ++i)
    {
        const unsigned row = firstRow_ + i;
        const RectF tile = layout.getTile(i);
        const bool isChosenRow = table_.getSelection() == row;
        if(isChosenRow)
            uiPainter::fillRect(tile, tok::withAlpha(BRONZE_LIGHT, CHOSEN_ALPHA * alpha));
        uiPainter::strokeRoundRect(uiPainter::snap(tile, uiPainter::getScale()), 0.f, tok::LINE_WIDTH,
                                   tok::withAlpha(BRONZE_LIGHT, (isChosenRow ? 1.f : EDGE_ALPHA) * alpha));
        const std::string& path = table_.getItemText(row, columns_.path);
        MapPicture* picture = pictures_.find(path);
        if(!picture && numNew < NEW_PICTURES_PER_FRAME)
        {
            ++numNew;
            picture = pictures_.make(path);
        }
        const RectF room = layout.getPicture(tile);
        if(picture)
        {
            const bool wasPainting = picture->detailed.isPainting();
            drawPicture(*picture, room, numPaintings < overview::getMaxThreads());
            if(!wasPainting && picture->detailed.isPainting())
                ++numPaintings;
        }
        const float textRoom = room.getWidth();
        const unsigned textColor = tok::toArgb(tok::withAlpha(tok::TEXT, alpha));
        const auto middleX = static_cast<int>(std::round((tile.left + tile.right) / 2.f));
        uiTable::drawFineText(*NormalFont, DrawPoint(middleX, static_cast<int>(layout.getNameMiddle(tile))),
                              table_.getItemText(row, columns_.name), FontStyle::CENTER | FontStyle::VCENTER, textColor,
                              textRoom);
        const std::string facts =
          table_.getItemText(row, columns_.players) + MIDDLE_DOT + table_.getItemText(row, columns_.size);
        uiTable::drawFineText(*NormalFont, DrawPoint(middleX, static_cast<int>(layout.getFactsMiddle(tile))), facts,
                              FontStyle::CENTER | FontStyle::VCENTER,
                              tok::toArgb(tok::withAlpha(tok::TEXT_QUIET, alpha)), textRoom);
    }
    if(numNew == 0 && numPaintings == 0)
        makeAhead(layout);
    uiTable::drawScrollBar(getScrollBar(), getButtonHeight(), getNumTileRows(layout), layout.getNumVisibleRows(),
                           firstRow_ / layout.getNumColumns(), hold_.getDirection());
}

void Gallery::makeAhead(const Layout& layout)
{
    const unsigned numColumns = layout.getNumColumns();
    const unsigned numTiles = layout.getNumVisibleRows() * numColumns;
    // A row above and a page below, not more than are kept
    const unsigned begin = firstRow_ - std::min(firstRow_, numColumns);
    const unsigned end = std::min({unsigned(table_.getNumRows()), firstRow_ + 2u * numTiles, begin + CACHE_CAPACITY});
    for(unsigned row = begin; row < end; ++row)
    {
        if(row >= firstRow_ && row < firstRow_ + numTiles)
            continue;
        const std::string& path = table_.getItemText(row, columns_.path);
        MapPicture* picture = pictures_.find(path);
        const bool isNew = !picture;
        if(isNew)
            picture = pictures_.make(path);
        const std::optional<RectF> place =
          picture ? getPlace(*picture, layout.getPicture(layout.getTile(row % numColumns))) : std::nullopt;
        if(place)
            picture->detailed.prepare(uiPainter::toRectF(toRect(*place)));
        if(isNew || (picture && picture->detailed.isPainting()))
            return;
    }
}

std::optional<RectF> getPlace(const MapPicture& picture, const RectF& room)
{
    const MapExtent mapSize = picture.original.getMapSize();
    if(prodOfComponents(mapSize) == 0)
        return std::nullopt;
    // The width of the map is scaled for the triangles of the nodes
    const auto mapWidth = static_cast<float>(mapSize.x * MINIMAP_SCALE_X);
    const auto mapHeight = static_cast<float>(mapSize.y);
    const float scale = std::min(room.getWidth() / mapWidth, room.getHeight() / mapHeight);
    const float width = mapWidth * scale;
    const float height = mapHeight * scale;
    const float left = (room.left + room.right - width) / 2.f;
    const float top = (room.top + room.bottom - height) / 2.f;
    return RectF(left, top, left + width, top + height);
}

std::optional<RectF> drawPicture(MapPicture& picture, const RectF& room, const bool mayPaint)
{
    const std::optional<RectF> place = getPlace(picture, room);
    if(!place)
        return std::nullopt;
    if(!picture.detailed.isCovering())
        picture.original.draw(toRect(*place));
    picture.detailed.draw(uiPainter::toRectF(toRect(*place)), mayPaint);
    return place;
}

void Gallery::drawSymbols() const
{
    const float alpha = uiTheme::getEntranceAlpha();
    const RectF visible = uiMenuTree::getVisible(getParent()->getSize());
    const auto [tableSymbol, gallerySymbol] = getSymbols();
    const bool isGallery = isChosen();
    for(const auto& [rect, symbol, isOn] :
        {std::tuple<RectF, uiMenuTree::Symbol, bool>{tableSymbol, uiMenuTree::Symbol::List, !isGallery},
         std::tuple<RectF, uiMenuTree::Symbol, bool>{gallerySymbol, uiMenuTree::Symbol::Grid, isGallery}})
    {
        const tok::Rgba color =
          tok::withAlpha(isOn ? BRONZE_LIGHT : tok::TEXT_QUIET, (isOn ? 1.f : SYMBOL_OFF_ALPHA) * alpha);
        if(isOn)
            uiPainter::strokeRoundRect(uiPainter::snap(rect, uiPainter::getScale()), 0.f, tok::LINE_WIDTH, color);
        uiMenuTree::drawSymbol(symbol, visible, (rect.left + rect.right) / 2.f, (rect.top + rect.bottom) / 2.f, color);
    }
}

} // namespace graphicsMod::uiMapGallery
