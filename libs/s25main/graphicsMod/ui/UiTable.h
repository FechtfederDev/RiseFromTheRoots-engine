// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "Rect.h"
#include "UiFont.h"
#include "UiPainter.h"
#include "ogl/FontStyle.h"
#include <functional>
#include <optional>
#include <string>
#include <vector>

class glFont;
enum class TableSortType;

/// Tables (ctrlTable) in the new menus drawn like a ledger: the headings of the columns in small bronze capitals with
/// an angle at the sorted one, hair lines between the rows, the chosen row with a bronze bar at the left and a thin
/// bar for the scroll position. Rows, columns, sorting, scrolling and messages stay those of RttR, the rows only get
/// higher.
namespace graphicsMod::uiTable {

/// The ledger is shown: the theme of the interface is shown and the new menus (switch ui_menu_tree) are on
bool isShown();

/// Draws a text of a cell finer than the text of the controls, shortened with an ellipsis to the room (units)
void drawFineText(const glFont& font, const DrawPoint& pos, const std::string& text, FontStyle style, unsigned color,
                  float room);

/// The text of a label of this size (units) shortened with an ellipsis to the room, as glFont shortens it
std::string fitLabel(float size, const std::string& text, float room, uiFont::Face face = uiFont::Face::Text);

/// Height of a row of a table with the font in units of the desktop: the height of the font, more in the ledger
unsigned getRowHeight(const glFont& font);

struct Column
{
    std::string title;
    TableSortType sortType;
    /// Place of the button of the column in the heading, units of the screen
    Rect header;
};

/// What a table shows in the current frame
struct View
{
    /// The whole table and its rows below the heading, units of the screen
    Rect area;
    Rect content;
    const glFont& font;
    std::vector<Column> columns;
    /// Sorted column with its direction
    std::optional<unsigned> sortColumn;
    bool isDescending;
    unsigned numRows;
    unsigned firstRow;
    /// Rows that fit below the heading
    unsigned numVisibleRows;
    std::optional<unsigned> selection;
    std::function<const std::string&(unsigned row, unsigned column)> getText;
    /// The scroll bar of the table (units of the screen) with the height of its arrow buttons at both ends and the
    /// arrow held at the moment (-1 up, 1 down, 0 none)
    Rect scrollBar{};
    unsigned scrollButtonHeight = 0;
    int scrollHeld = 0;
};

/// Units of the screen: the gap between an arrow button of the scroll bar and its track, and the gap between the
/// ledger (its frame and rules) and the scroll bar
constexpr unsigned SCROLL_ARROW_GAP = 4u;
constexpr unsigned SCROLL_TABLE_GAP = 5u;

/// Draws the table as a ledger, false while it is not shown: the table draws itself then
bool draw(const View& view);

/// The handle of the scroll position in a strip at the right of rows (units of the screen): it covers the visible
/// rows over the whole width of the strip
uiPainter::RectF getScrollHandle(const uiPainter::RectF& strip, unsigned numRows, unsigned numVisibleRows,
                                 unsigned firstRow);
/// The track between the two arrow buttons of a scroll bar, a gap short of each (units of the screen)
uiPainter::RectF getScrollTrack(const uiPainter::RectF& bar, float buttonHeight);
/// Draws the scroll bar in the ledger: an arrow button at each end (a chevron in a thin bronze frame, filled while
/// held, dim at the end of the rows) and between them the thin bar with the handle of the scroll position. Nothing
/// while all rows are visible. held is -1 for the upper, 1 for the lower arrow, 0 for none.
void drawScrollBar(const uiPainter::RectF& bar, float buttonHeight, unsigned numRows, unsigned numVisibleRows,
                   unsigned firstRow, int held);

/// A held arrow button of a scroll bar: scrolls once at the press, after a delay again and again until it is
/// released, as the arrows of the original do
class ScrollHold
{
public:
    /// Starts holding the arrow (-1 up, 1 down) at the time in ms
    void press(int direction, unsigned now);
    void release() { direction_ = 0; }
    /// Held arrow, -1 up, 1 down, 0 none
    int getDirection() const { return direction_; }
    /// The direction to scroll one more step at the time while the arrow is held, else 0. Ends the hold when the
    /// mouse button is no longer down.
    int poll(unsigned now, bool isButtonDown);

private:
    int direction_ = 0;
    unsigned next_ = 0;
};

} // namespace graphicsMod::uiTable
