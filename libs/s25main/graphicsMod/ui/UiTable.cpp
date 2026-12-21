// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiTable.h"
#include "RTTR_Assert.h"
#include "UiFont.h"
#include "UiPainter.h"
#include "UiSettingsPage.h"
#include "UiTheme.h"
#include "UiTokens.h"
#include "controls/ctrlTable.h"
#include "drivers/VideoDriverWrapper.h"
#include "ogl/FontStyle.h"
#include "ogl/glFont.h"
#include <algorithm>
#include <cmath>
#include <optional>
#include <string>

namespace graphicsMod::uiTable {

namespace {
    namespace tok = uiTokens;
    using uiPainter::RectF;

    /// A row is this many lines of its font high, as the rows of the ledger in the design (60 pixels for a text of 36)
    constexpr float ROW_LINES = 1.5f;
    /// Headings of the columns: capitals of this part of the line, inset from the edge of the column
    constexpr float HEADER_TEXT_PART = 0.8f;
    /// Text of the cells: a little smaller than the text of the controls, as a ledger is written finer
    constexpr float CELL_TEXT_PART = 0.85f;
    constexpr float CELL_INSET_PART = 0.45f;
    /// The angle of the sorted column: its size as part of the line and its gap after the heading
    constexpr float SORT_ANGLE_PART = 0.35f;
    constexpr float SORT_ANGLE_GAP_PART = 0.4f;
    /// The bar of the chosen row and the bar of the scroll position, units of the desktop
    constexpr float SELECTION_BAR_WIDTH = 2.f;
    constexpr float SCROLL_TRACK_WIDTH = 1.5f;
    constexpr float SCROLL_THUMB_WIDTH = 3.f;

    constexpr tok::Rgba BRONZE_LIGHT(0xd8, 0xb7, 0x80, 0xff);
    constexpr tok::Rgba TEXT_CHOSEN(0xfb, 0xf3, 0xe6, 0xff);
    constexpr float RULE_ALPHA = 0.55f;
    constexpr float HAIRLINE_ALPHA = 0.1f;
    constexpr float SELECTION_ALPHA = 0.16f;
    constexpr float STRIPE_ALPHA = 0.018f;
    constexpr float SCROLL_TRACK_ALPHA = 0.18f;
    constexpr float SCROLL_THUMB_ALPHA = 0.8f;
    /// The arrow buttons: the chevron as part of the button, the frame and fill, dim at the end of the rows
    constexpr float ARROW_CHEVRON_PART = 0.26f;
    constexpr float ARROW_INSET = 1.f;
    constexpr float ARROW_FRAME_ALPHA = 0.45f;
    constexpr float ARROW_HOVER_ALPHA = 0.14f;
    constexpr float ARROW_HELD_ALPHA = 0.3f;
    constexpr float ARROW_DIM = 0.4f;
    /// A held arrow scrolls again after this delay and then every interval (ms)
    constexpr unsigned HOLD_DELAY = 400;
    constexpr unsigned HOLD_INTERVAL = 70;

    enum class Align
    {
        Left,
        Centre,
        Right
    };

    /// Numbers stand in the middle of their column, sizes at the right as in a ledger
    Align getAlign(const TableSortType sortType)
    {
        switch(sortType)
        {
            case TableSortType::Number: return Align::Centre;
            case TableSortType::MapSize: return Align::Right;
            case TableSortType::String:
            case TableSortType::Date:
            case TableSortType::Time:
            case TableSortType::Default: return Align::Left;
        }
        return Align::Left;
    }

    FontStyle toStyle(const Align align)
    {
        switch(align)
        {
            case Align::Centre: return FontStyle::CENTER | FontStyle::VCENTER;
            case Align::Right: return FontStyle::RIGHT | FontStyle::VCENTER;
            case Align::Left: break;
        }
        return FontStyle::LEFT | FontStyle::VCENTER;
    }

    float getAnchor(const Align align, const float left, const float right, const float inset)
    {
        switch(align)
        {
            case Align::Centre: return (left + right) / 2.f;
            case Align::Right: return right - inset;
            case Align::Left: break;
        }
        return left + inset;
    }

    /// The text shortened with an ellipsis to the room, as glFont shortens it
    std::string fitLabel(const float size, const std::string& text, const float room)
    {
        const std::optional<float> width = uiTheme::getLabelWidth(uiFont::Face::Text, size, text);
        if(!width || *width <= room)
            return text;
        const std::u32string chars = uiFont::decode(text);
        const std::string ellipsis = "...";
        // The longest start that fits with the ellipsis
        size_t lo = 0, hi = chars.size();
        while(lo < hi)
        {
            const size_t mid = (lo + hi + 1) / 2;
            const std::string candidate = uiFont::encode(chars.substr(0, mid)) + ellipsis;
            if(uiTheme::getLabelWidth(uiFont::Face::Text, size, candidate).value_or(0.f) <= room)
                lo = mid;
            else
                hi = mid - 1;
        }
        return uiFont::encode(chars.substr(0, lo)) + ellipsis;
    }

    void drawRule(const float left, const float right, const float bottom, const float height, const tok::Rgba color)
    {
        uiPainter::fillRect(uiPainter::snap(RectF(left, bottom - height, right, bottom), uiPainter::getScale()), color);
    }

    void drawHeader(const View& view, const Column& column, const bool isSorted, const float alpha)
    {
        if(column.header.getSize().x == 0 || column.title.empty())
            return;
        const auto lineHeight = static_cast<float>(view.font.getHeight());
        const float inset = CELL_INSET_PART * lineHeight;
        const Align align = getAlign(column.sortType);
        const auto left = static_cast<float>(column.header.left);
        const auto right = static_cast<float>(column.header.right);
        const float middle = static_cast<float>(column.header.top + column.header.bottom) / 2.f;
        const std::string upper = uiFont::encode(uiFont::toUpper(uiFont::decode(column.title)));
        const float size = HEADER_TEXT_PART * lineHeight;
        const unsigned color = tok::toArgb(tok::withAlpha(BRONZE_LIGHT, alpha));
        const DrawPoint pos(static_cast<int>(std::round(getAnchor(align, left, right, inset))),
                            static_cast<int>(std::round(middle)));
        if(!uiTheme::drawLabel(uiFont::Face::Text, size, pos, upper, toStyle(align), color))
            view.font.draw(pos, column.title, toStyle(align), color);
        if(!isSorted)
            return;
        // An angle after the heading, pointing down for ascending and up for descending
        const float width = uiTheme::getLabelWidth(uiFont::Face::Text, size, upper)
                              .value_or(static_cast<float>(view.font.getWidth(column.title)));
        const float textRight = align == Align::Left ?
                                  pos.x + width :
                                  align == Align::Centre ? pos.x + width / 2.f : static_cast<float>(pos.x);
        const float half = SORT_ANGLE_PART * lineHeight / 2.f;
        const float x = textRight + SORT_ANGLE_GAP_PART * lineHeight + half;
        if(align == Align::Right || x + half > right)
            return;
        const float tip = view.isDescending ? -half / 2.f : half / 2.f;
        const tok::Rgba lineColor = tok::withAlpha(BRONZE_LIGHT, alpha);
        uiPainter::line(x - half, middle - tip, x, middle + tip, 1.5f * tok::LINE_WIDTH, lineColor);
        uiPainter::line(x, middle + tip, x + half, middle - tip, 1.5f * tok::LINE_WIDTH, lineColor);
    }
} // namespace

bool isShown()
{
    return uiSettingsPage::isShown();
}

void drawFineText(const glFont& font, const DrawPoint& pos, const std::string& text, const FontStyle style,
                  const unsigned color, const float room)
{
    const float size = CELL_TEXT_PART * uiTheme::getTextSize(font.getHeight(), false);
    if(!uiTheme::drawLabel(uiFont::Face::Text, size, pos, fitLabel(size, text, room), style, color))
        font.draw(pos, text, style, color, static_cast<unsigned short>(std::max(0.f, room)));
}

unsigned getRowHeight(const glFont& font)
{
    const unsigned lineHeight = font.getHeight();
    return isShown() ? static_cast<unsigned>(std::lround(ROW_LINES * static_cast<float>(lineHeight))) : lineHeight;
}

bool draw(const View& view)
{
    if(!isShown())
        return false;
    RTTR_Assert(view.getText);
    const float alpha = uiTheme::getEntranceAlpha();
    const auto left = static_cast<float>(view.area.left);
    const auto lineHeight = static_cast<float>(view.font.getHeight());
    const float inset = CELL_INSET_PART * lineHeight;
    float right = left;
    for(const Column& column : view.columns)
        right = std::max(right, static_cast<float>(column.header.right));

    for(unsigned c = 0; c < view.columns.size(); ++c)
        drawHeader(view, view.columns[c], view.sortColumn == c, alpha);
    const auto contentTop = static_cast<float>(view.content.top);
    drawRule(left, right, contentTop, 2.f * tok::LINE_WIDTH, tok::withAlpha(BRONZE_LIGHT, RULE_ALPHA * alpha));

    const auto rowHeight = static_cast<float>(getRowHeight(view.font));
    const unsigned numRows = std::min(view.numVisibleRows, view.numRows - std::min(view.numRows, view.firstRow));
    for(unsigned i = 0; i < numRows; ++i)
    {
        const unsigned row = view.firstRow + i;
        const float top = contentTop + static_cast<float>(i) * rowHeight;
        const float bottom = top + rowHeight;
        const bool isChosen = view.selection == row;
        if(isChosen)
        {
            uiPainter::fillRect(RectF(left, top, right, bottom), tok::withAlpha(BRONZE_LIGHT, SELECTION_ALPHA * alpha));
            uiPainter::fillRect(
              uiPainter::snap(RectF(left, top, left + SELECTION_BAR_WIDTH, bottom), uiPainter::getScale()),
              tok::withAlpha(BRONZE_LIGHT, alpha));
        } else if(row % 2u)
            uiPainter::fillRect(RectF(left, top, right, bottom), tok::withAlpha(tok::TEXT, STRIPE_ALPHA * alpha));
        const unsigned color = tok::toArgb(tok::withAlpha(isChosen ? TEXT_CHOSEN : tok::TEXT, alpha));
        const float middle = (top + bottom) / 2.f;
        for(unsigned c = 0; c < view.columns.size(); ++c)
        {
            const Column& column = view.columns[c];
            const int width = column.header.getSize().x;
            if(width <= 0)
                continue;
            const Align align = getAlign(column.sortType);
            const DrawPoint pos(static_cast<int>(std::round(getAnchor(align, static_cast<float>(column.header.left),
                                                                      static_cast<float>(column.header.right), inset))),
                                static_cast<int>(std::round(middle)));
            drawFineText(view.font, pos, view.getText(row, c), toStyle(align), color,
                         static_cast<float>(width) - 2.f * inset);
        }
        drawRule(left, right, bottom, tok::LINE_WIDTH, tok::withAlpha(BRONZE_LIGHT, HAIRLINE_ALPHA * alpha));
    }
    const float tableBottom = contentTop + static_cast<float>(view.numVisibleRows) * rowHeight;
    drawRule(left, right, tableBottom + 2.f * tok::LINE_WIDTH, 2.f * tok::LINE_WIDTH,
             tok::withAlpha(BRONZE_LIGHT, RULE_ALPHA * alpha));

    // A thin bar for the scroll position in the place of the scroll bar, which still takes the clicks
    const RectF bar(static_cast<float>(view.scrollBar.left), static_cast<float>(view.scrollBar.top),
                    static_cast<float>(view.scrollBar.right), static_cast<float>(view.scrollBar.bottom));
    drawScrollBar(bar, static_cast<float>(view.scrollButtonHeight), view.numRows, view.numVisibleRows, view.firstRow,
                  view.scrollHeld);
    return true;
}

RectF getScrollHandle(const RectF& strip, const unsigned numRows, const unsigned numVisibleRows,
                      const unsigned firstRow)
{
    if(numRows == 0u)
        return RectF(strip.left, strip.top, strip.right, strip.bottom);
    const float height = strip.getHeight();
    const float part = static_cast<float>(numVisibleRows) / static_cast<float>(numRows);
    const float start = static_cast<float>(firstRow) / static_cast<float>(numRows);
    const float top = strip.top + start * height;
    return RectF(strip.left, top, strip.right, std::min(strip.bottom, top + part * height));
}

RectF getScrollTrack(const RectF& bar, const float buttonHeight)
{
    const auto gap = static_cast<float>(SCROLL_ARROW_GAP);
    const float top = bar.top + buttonHeight + gap;
    return RectF(bar.left, top, bar.right, std::max(top, bar.bottom - buttonHeight - gap));
}

namespace {
    void drawArrow(const RectF& button, const bool isUp, const bool isDim, const bool isHeld, const float alpha)
    {
        const RectF box(button.left + ARROW_INSET, button.top + ARROW_INSET, button.right - ARROW_INSET,
                        button.bottom - ARROW_INSET);
        const float dim = isDim ? ARROW_DIM : 1.f;
        const auto mouse = VIDEODRIVER.getMousePos();
        const bool isHover = !isDim && mouse.x >= button.left && mouse.x < button.right && mouse.y >= button.top
                             && mouse.y < button.bottom;
        const float radius = box.getWidth() / 5.f;
        if(isHeld || isHover)
        {
            const float fill = isHeld ? ARROW_HELD_ALPHA : ARROW_HOVER_ALPHA;
            uiPainter::fillRoundRect(box, radius, tok::withAlpha(BRONZE_LIGHT, fill * alpha));
        }
        uiPainter::strokeRoundRect(box, radius, tok::LINE_WIDTH,
                                   tok::withAlpha(BRONZE_LIGHT, ARROW_FRAME_ALPHA * dim * alpha));
        const float x = (box.left + box.right) / 2.f;
        const float y = (box.top + box.bottom) / 2.f;
        const float half = ARROW_CHEVRON_PART * box.getWidth();
        const float tip = isUp ? -half / 2.f : half / 2.f;
        const tok::Rgba color = tok::withAlpha(BRONZE_LIGHT, dim * alpha);
        uiPainter::line(x - half, y - tip, x, y + tip, 1.5f * tok::LINE_WIDTH, color);
        uiPainter::line(x, y + tip, x + half, y - tip, 1.5f * tok::LINE_WIDTH, color);
    }
} // namespace

void drawScrollBar(const RectF& bar, const float buttonHeight, const unsigned numRows, const unsigned numVisibleRows,
                   const unsigned firstRow, const int held)
{
    if(numRows <= numVisibleRows)
        return;
    const float alpha = uiTheme::getEntranceAlpha();
    const bool isLast = firstRow + numVisibleRows >= numRows;
    if(buttonHeight > 0.f && bar.getHeight() >= 2.f * buttonHeight)
    {
        drawArrow(RectF(bar.left, bar.top, bar.right, bar.top + buttonHeight), true, firstRow == 0u, held < 0, alpha);
        drawArrow(RectF(bar.left, bar.bottom - buttonHeight, bar.right, bar.bottom), false, isLast, held > 0, alpha);
    }
    const RectF strip = getScrollTrack(bar, buttonHeight);
    const float x = (strip.left + strip.right) / 2.f;
    uiPainter::fillRoundRect(RectF(x - SCROLL_TRACK_WIDTH / 2.f, strip.top, x + SCROLL_TRACK_WIDTH / 2.f, strip.bottom),
                             SCROLL_TRACK_WIDTH / 2.f, tok::withAlpha(BRONZE_LIGHT, SCROLL_TRACK_ALPHA * alpha));
    const RectF handle = getScrollHandle(strip, numRows, numVisibleRows, firstRow);
    uiPainter::fillRoundRect(
      RectF(x - SCROLL_THUMB_WIDTH / 2.f, handle.top, x + SCROLL_THUMB_WIDTH / 2.f, handle.bottom),
      SCROLL_THUMB_WIDTH / 2.f, tok::withAlpha(BRONZE_LIGHT, SCROLL_THUMB_ALPHA * alpha));
}

void ScrollHold::press(const int direction, const unsigned now)
{
    direction_ = direction;
    next_ = now + HOLD_DELAY;
}

int ScrollHold::poll(const unsigned now, const bool isButtonDown)
{
    if(direction_ == 0)
        return 0;
    if(!isButtonDown)
    {
        direction_ = 0;
        return 0;
    }
    if(now < next_)
        return 0;
    next_ = now + HOLD_INTERVAL;
    return direction_;
}

} // namespace graphicsMod::uiTable
