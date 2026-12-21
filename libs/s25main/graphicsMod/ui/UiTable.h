// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "Rect.h"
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
};

/// Draws the table as a ledger, false while it is not shown: the table draws itself then
bool draw(const View& view);

/// The handle of the scroll position in a strip at the right of rows (units of the screen): it covers the visible
/// rows over the whole width of the strip
uiPainter::RectF getScrollHandle(const uiPainter::RectF& strip, unsigned numRows, unsigned numVisibleRows,
                                 unsigned firstRow);
/// Draws the scroll position as a thin bar in the middle of the strip, nothing while all rows are visible
void drawScrollBar(const uiPainter::RectF& strip, unsigned numRows, unsigned numVisibleRows, unsigned firstRow);

} // namespace graphicsMod::uiTable
