// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "UiPainter.h"
#include "UiTable.h"
#include "Window.h"
#include <list>
#include <memory>
#include <optional>
#include <string>
#include <utility>

class ctrlTable;
class PreviewMinimap;

/// The maps of the selection of maps as pictures instead of a table: a tile for each row of the table with the drawn
/// map, its name and below it the players and the size. The tiles show the rows of the table in its order, a click
/// chooses the row of the table and a double click starts it, as in the table. The wheel of the mouse, or a click on or
/// a drag of the thin bar at the right as at a table, scrolls the rows of tiles. Two symbols above it switch between
/// the table and the pictures; the choice is kept (switch ui_map_gallery).
namespace graphicsMod::uiMapGallery {

/// The pictures are chosen instead of the table
bool isChosen();
void choose(bool isGallery);

/// Columns of the table the tiles show
struct Columns
{
    unsigned name;
    unsigned players;
    unsigned size;
    /// Path of the map file
    unsigned path;
};

/// Places of the tiles in units of the desktop
class Layout
{
public:
    /// area: room of the tiles; lineHeight: height of the text of the controls
    Layout(const uiPainter::RectF& area, float lineHeight);

    unsigned getNumColumns() const { return numColumns_; }
    /// Rows of tiles that fit into the area, at least one
    unsigned getNumVisibleRows() const;
    /// The tile at the place in the area, counting from the first visible one
    uiPainter::RectF getTile(unsigned visibleIndex) const;
    /// The picture of the map in a tile and the middle of its two lines below it
    uiPainter::RectF getPicture(const uiPainter::RectF& tile) const;
    float getNameMiddle(const uiPainter::RectF& tile) const;
    float getFactsMiddle(const uiPainter::RectF& tile) const;

private:
    uiPainter::RectF area_;
    float lineHeight_;
    unsigned numColumns_;
    unsigned numRows_;
    float tileWidth_;
    float tileHeight_;
};

/// Pictures of maps drawn from their files, the last ones used kept
class PictureCache
{
public:
    explicit PictureCache(unsigned capacity);
    ~PictureCache();
    PictureCache(const PictureCache&) = delete;
    PictureCache& operator=(const PictureCache&) = delete;

    /// The picture of the map file, nullptr while it is not made or if the file cannot be read
    PreviewMinimap* find(const std::string& path);
    /// Makes the picture of the map file (reads the file), nullptr if it cannot be read
    PreviewMinimap* make(const std::string& path);
    unsigned size() const { return static_cast<unsigned>(pictures_.size()); }

private:
    unsigned capacity_;
    /// Most recently used first; nullptr for files that cannot be read
    std::list<std::pair<std::string, std::unique_ptr<PreviewMinimap>>> pictures_;
};

/// Draws the picture of a map in the middle of the room in the aspect of the map (units of the screen) and returns
/// where, nothing for a map without nodes
std::optional<uiPainter::RectF> drawPicture(PreviewMinimap& picture, const uiPainter::RectF& room);

/// The tiles and the two symbols to switch between the table and the pictures, as a control of the desktop placed
/// over the table and the line above it
class Gallery : public Window
{
public:
    Gallery(Window* parent, unsigned id, ctrlTable& table, Columns columns);
    ~Gallery() override;

    /// Places the tiles in the area and the symbols right in the line above it (units of the desktop); the table
    /// is hidden while the pictures are chosen
    void place(const uiPainter::RectF& area, const uiPainter::RectF& symbols);
    /// Back to the table, as without the new menus
    void hide();

    /// Rectangles of the two symbols: the table and the pictures (units of the screen)
    std::pair<uiPainter::RectF, uiPainter::RectF> getSymbols() const;
    unsigned getFirstRow() const { return firstRow_; }
    /// The scroll bar at the right of the tiles: the arrow buttons at both ends (as wide as the bar is) and between
    /// them the strip with the bar of the scroll position and its handle while not all tiles are visible (units of
    /// the screen)
    uiPainter::RectF getScrollBar() const;
    float getButtonHeight() const;
    /// The right edge of the last tile of a row, a gap short of the scroll bar (units of the screen)
    float getTilesRight() const;
    uiPainter::RectF getScrollStrip() const;
    std::optional<uiPainter::RectF> getScrollHandle() const;

    bool msgLeftDown(const MouseCoords& mc) override;
    bool msgLeftUp(const MouseCoords& mc) override;
    bool msgMouseMove(const MouseCoords& mc) override;
    bool msgWheelUp(const MouseCoords& mc) override;
    bool msgWheelDown(const MouseCoords& mc) override;

protected:
    void drawImpl() override;

private:
    Layout getLayout() const;
    uiPainter::RectF getArea() const;
    std::optional<unsigned> getRowAt(const Position& pos) const;
    /// Rows of tiles of all maps
    unsigned getNumTileRows(const Layout& layout) const;
    /// A click on the strip: the handle is dragged, above or below it scrolls by half the visible rows
    void clickScrollStrip(const Position& pos);
    /// Steps of a held arrow, once per frame
    void tick();
    void scroll(int rows);
    void scrollTo(int tileRow);
    /// Scrolls so that the chosen row is visible after it changed
    void followSelection();
    void drawSymbols() const;

    ctrlTable& table_;
    Columns columns_;
    uiPainter::RectF area_{0.f, 0.f, 0.f, 0.f};
    uiPainter::RectF symbols_{0.f, 0.f, 0.f, 0.f};
    bool isPlaced_ = false;
    unsigned firstRow_ = 0;
    std::optional<unsigned> followed_;
    /// While the handle is dragged: the place where it was caught and the first row of tiles then
    std::optional<std::pair<int, unsigned>> drag_;
    uiTable::ScrollHold hold_;
    PictureCache pictures_;
};

} // namespace graphicsMod::uiMapGallery
