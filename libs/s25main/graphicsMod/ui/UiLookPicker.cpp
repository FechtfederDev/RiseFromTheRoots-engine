// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiLookPicker.h"
#include "Loader.h"
#include "RTTR_Assert.h"
#include "UiFont.h"
#include "UiMenuTreeControls.h"
#include "UiSettingsPage.h"
#include "UiTheme.h"
#include "UiTokens.h"
#include "driver/KeyEvent.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "ogl/FontStyle.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "ogl/glFont.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace graphicsMod::uiLookPicker {

namespace {
    namespace tok = uiTokens;
    using uiPainter::RectF;
    using uiSettingsPage::design::CANVAS_HEIGHT;

    /// The design on a canvas of 2160 pixels height, like the pages of the menus
    constexpr float PADDING = 60.f;
    constexpr float TITLE_SIZE = 64.f;
    constexpr float TITLE_HEIGHT = 120.f;
    constexpr float CLOSE_SIZE = 32.f;
    constexpr float NOTE_HEIGHT = 80.f;
    /// Space between the field that opens the window and the window, and to the edges of the visible part
    constexpr float ANCHOR_GAP = 24.f;
    constexpr float EDGE_GAP = 24.f;
    constexpr float MIN_WIDTH = 720.f;
    /// Portraits: up to 7 in a row; the pictures of RttR are 34 x 47 pixels
    constexpr unsigned PICTURE_COLUMNS = 7;
    constexpr float PICTURE_CELL_WIDTH = 180.f;
    constexpr float PICTURE_INSET = 20.f;
    constexpr float PICTURE_ASPECT = 47.f / 34.f;
    constexpr float PICTURE_NAME_HEIGHT = 54.f;
    /// A portrait cell is at least this many lines of its text wide, so that the names fit
    constexpr float PICTURE_MIN_WIDTH_LINES = 6.f;
    /// Colours: all in one row, the name of the player who has one below it
    constexpr unsigned SWATCH_COLUMNS = 11;
    constexpr float SWATCH_SIZE = 104.f;
    constexpr float SWATCH_NAME_HEIGHT = 56.f;
    /// Lists: one column, three for many short entries (teams)
    constexpr unsigned LIST_MAX_ROWS = 6;
    constexpr unsigned LIST_WIDE_COLUMNS = 3;
    constexpr float LIST_WIDTH = 640.f;
    constexpr float LIST_NARROW_WIDTH = 220.f;
    constexpr float LIST_ROW_HEIGHT = 76.f;
    constexpr float LIST_SYMBOL_LEFT = 46.f;
    constexpr float LIST_TEXT_LEFT = 96.f;
    constexpr float LIST_BAR_WIDTH = 6.f;
    constexpr float GAP = 20.f;
    /// A cell is at least this many lines of its text high
    constexpr float NAME_LINES = 1.4f;
    constexpr float ROW_LINES = 1.8f;
    constexpr float NOTE_LINES = 2.f;
    constexpr float BADGE_RADIUS = 18.f;

    constexpr tok::Rgba BRONZE(0xc4, 0xa0, 0x6a, 0xff);
    constexpr tok::Rgba BRONZE_LIGHT(0xd8, 0xb7, 0x80, 0xff);
    constexpr tok::Rgba CELL_EDGE(0x5d, 0x57, 0x4b, 0xff);
    constexpr tok::Rgba DIM(0x0d, 0x0f, 0x11, 0x8c);
    constexpr float INNER_LINE_ALPHA = 0.35f;
    constexpr float TAKEN_ALPHA = 0.28f;

    struct Grid
    {
        unsigned columns;
        float cellWidth, cellHeight;
    };

    Grid getGrid(const Choices& choices, const float scale, const float lineHeight)
    {
        const auto count = static_cast<unsigned>(choices.entries.size());
        switch(choices.kind)
        {
            case Kind::Pictures:
            {
                const float width = std::max(PICTURE_CELL_WIDTH * scale, PICTURE_MIN_WIDTH_LINES * lineHeight);
                const float picture = (width - 2.f * PICTURE_INSET * scale) * PICTURE_ASPECT;
                return Grid{std::min(count, PICTURE_COLUMNS), width,
                            PICTURE_INSET * scale + picture
                              + std::max(PICTURE_NAME_HEIGHT * scale, NAME_LINES * lineHeight)};
            }
            case Kind::Swatches:
                return Grid{std::min(count, SWATCH_COLUMNS), SWATCH_SIZE * scale,
                            SWATCH_SIZE * scale + std::max(SWATCH_NAME_HEIGHT * scale, NAME_LINES * lineHeight)};
            case Kind::List:
            {
                const bool isWide = count > LIST_MAX_ROWS;
                return Grid{isWide ? LIST_WIDE_COLUMNS : 1u, (isWide ? LIST_NARROW_WIDTH : LIST_WIDTH) * scale,
                            std::max(LIST_ROW_HEIGHT * scale, ROW_LINES * lineHeight)};
            }
        }
        RTTR_Assert(false);
        return Grid{1u, 0.f, 0.f};
    }

    RectF offsetBy(const RectF& rect, const DrawPoint& origin)
    {
        return RectF(rect.left + static_cast<float>(origin.x), rect.top + static_cast<float>(origin.y),
                     rect.right + static_cast<float>(origin.x), rect.bottom + static_cast<float>(origin.y));
    }

    DrawPoint toPoint(const float x, const float y)
    {
        return DrawPoint(static_cast<int>(std::round(x)), static_cast<int>(std::round(y)));
    }

    void drawCheckMark(const float x, const float y, const float size, const tok::Rgba color)
    {
        const float width = std::max(2.f * tok::LINE_WIDTH, size / 6.f);
        uiPainter::line(x - size / 2.f, y, x - size / 6.f, y + size / 3.f, width, color);
        uiPainter::line(x - size / 6.f, y + size / 3.f, x + size / 2.f, y - size / 3.f, width, color);
    }
} // namespace

bool isChoosable(const Choices& choices, const unsigned index)
{
    return index < choices.entries.size() && !choices.entries[index].isTaken;
}

Layout getLayout(const Choices& choices, const RectF& anchor, const RectF& visible, const float lineHeight,
                 const float titleWidth)
{
    const float scale = visible.getHeight() / CANVAS_HEIGHT;
    const Grid grid = getGrid(choices, scale, lineHeight);
    const auto count = static_cast<unsigned>(choices.entries.size());
    const unsigned rows = grid.columns ? (count + grid.columns - 1u) / grid.columns : 0u;
    const float gap = GAP * scale;
    const float contentWidth =
      static_cast<float>(grid.columns) * grid.cellWidth + static_cast<float>(std::max(grid.columns, 1u) - 1u) * gap;
    const float contentHeight =
      static_cast<float>(rows) * grid.cellHeight + static_cast<float>(std::max(rows, 1u) - 1u) * gap;
    const float padding = PADDING * scale;
    const float titleHeight = std::max(TITLE_HEIGHT * scale, NOTE_LINES * lineHeight);
    const float noteHeight = choices.note.empty() ? 0.f : std::max(NOTE_HEIGHT * scale, NOTE_LINES * lineHeight);
    const float width =
      std::max({contentWidth, MIN_WIDTH * scale, titleWidth + (GAP + CLOSE_SIZE) * scale}) + 2.f * padding;
    // A single column of texts fills the width of the window
    const float cellWidth = grid.columns == 1u && choices.kind == Kind::List ? width - 2.f * padding : grid.cellWidth;
    const float height = 2.f * padding + titleHeight + contentHeight + noteHeight;

    // Centred below the field, else above it, else as low as it fits
    const float edge = EDGE_GAP * scale;
    const float anchorGap = ANCHOR_GAP * scale;
    const float left = std::clamp((anchor.left + anchor.right - width) / 2.f, visible.left + edge,
                                  std::max(visible.left + edge, visible.right - edge - width));
    float top = anchor.bottom + anchorGap;
    if(top + height > visible.bottom - edge)
    {
        top = anchor.top - anchorGap - height;
        if(top < visible.top + edge)
            top = std::max(visible.top + edge, visible.bottom - edge - height);
    }

    Layout layout{RectF(left, top, left + width, top + height),
                  RectF(left + width - padding - CLOSE_SIZE * scale, top + padding, left + width - padding,
                        top + padding + CLOSE_SIZE * scale),
                  top + padding,
                  std::max(TITLE_SIZE * scale, lineHeight),
                  top + height - padding - noteHeight / 2.f,
                  {}};
    const float cellsTop = top + padding + titleHeight;
    for(unsigned i = 0; i < count; ++i)
    {
        const float cellLeft = left + padding + static_cast<float>(i % grid.columns) * (cellWidth + gap);
        const float cellTop = cellsTop + static_cast<float>(i / grid.columns) * (grid.cellHeight + gap);
        layout.cells.emplace_back(cellLeft, cellTop, cellLeft + cellWidth, cellTop + grid.cellHeight);
    }
    return layout;
}

Picker::Picker(Window* parent, const unsigned id) : Window(parent, id, DrawPoint(0, 0))
{
    setVisible(false);
}

void Picker::open(const Rect& anchor, Source source, Choose choose)
{
    source_ = std::move(source);
    choose_ = std::move(choose);
    anchor_ = Rect::move(anchor, -getParent()->getDrawPos());
    hover_.reset();
    pressed_.reset();
    Window& desktop = *getParent();
    resize(desktop.getSize());
    setVisible(true);
    // Every click goes to the window while it is open, also the ones beside it
    desktop.lockRegion(this, desktop.getDrawRect());
    warpToFirstEntry();
}

void Picker::warpToFirstEntry()
{
    // A list is chosen from with the mouse on its first entry: that saves the way across the window for each of the
    // many slots of a game with computer players. Touch has no pointer to move.
    const Choices choices = getChoices();
    if(choices.kind != Kind::List || VIDEODRIVER.isTouch())
        return;
    const Layout layout = getCurrentLayout(choices);
    if(layout.cells.empty())
        return;
    const RectF& cell = layout.cells.front();
    const DrawPoint origin = getParent()->getDrawPos();
    const Position middle(static_cast<int>(std::lround((cell.left + cell.right) / 2.f)) + origin.x,
                          static_cast<int>(std::lround((cell.top + cell.bottom) / 2.f)) + origin.y);
    if(!pointerBefore_)
        pointerBefore_ = VIDEODRIVER.getMousePos();
    VIDEODRIVER.setMousePos(middle);
    hover_ = 0u;
}

void Picker::close()
{
    if(!isVisible())
        return;
    setVisible(false);
    pressed_.reset();
    // The pointer goes back to where it was before the list took it to its first entry
    if(pointerBefore_)
        VIDEODRIVER.setMousePos(*pointerBefore_);
    pointerBefore_.reset();
    getParent()->freeRegion(this);
    source_ = nullptr;
    choose_ = nullptr;
}

Choices Picker::getChoices() const
{
    return source_ ? source_() : Choices{Kind::List, {}, {}, {}, std::nullopt, {}};
}

Layout Picker::getCurrentLayout(const Choices& choices) const
{
    const Window& desktop = *getParent();
    const glFont* font = NormalFont;
    const RectF visible = uiMenuTree::getVisible(desktop.getSize());
    const float lineHeight = font ? static_cast<float>(font->getHeight()) : 0.f;
    const float titleSize = std::max(TITLE_SIZE * visible.getHeight() / CANVAS_HEIGHT, lineHeight);
    float titleWidth = uiTheme::getLabelWidth(uiFont::Face::Title, titleSize, choices.title).value_or(0.f);
    if(font && !choices.subject.empty())
        titleWidth += GAP * visible.getHeight() / CANVAS_HEIGHT + static_cast<float>(font->getWidth(choices.subject));
    return getLayout(choices, uiPainter::toRectF(anchor_), visible, lineHeight, titleWidth);
}

std::optional<unsigned> Picker::getEntryAt(const Layout& layout, const Position& pos) const
{
    const DrawPoint origin = getParent()->getDrawPos();
    const auto x = static_cast<float>(pos.x - origin.x);
    const auto y = static_cast<float>(pos.y - origin.y);
    for(unsigned i = 0; i < layout.cells.size(); ++i)
    {
        const RectF& cell = layout.cells[i];
        if(x >= cell.left && x < cell.right && y >= cell.top && y < cell.bottom)
            return i;
    }
    return std::nullopt;
}

bool Picker::msgLeftDown(const MouseCoords& mc)
{
    if(!isVisible())
        return false;
    const Choices choices = getChoices();
    const Layout layout = getCurrentLayout(choices);
    const DrawPoint origin = getParent()->getDrawPos();
    const RectF frame = offsetBy(layout.frame, origin);
    const bool isInside =
      mc.pos.x >= frame.left && mc.pos.x < frame.right && mc.pos.y >= frame.top && mc.pos.y < frame.bottom;
    const RectF closeArea = offsetBy(layout.close, origin).grown(layout.close.getWidth() / 2.f);
    const bool isClose = mc.pos.x >= closeArea.left && mc.pos.x < closeArea.right && mc.pos.y >= closeArea.top
                         && mc.pos.y < closeArea.bottom;
    if(!isInside || isClose)
    {
        close();
        return true;
    }
    // An entry is chosen when the button is released on it again: the release of the click stays with the window
    // and does not reach the controls below it
    const std::optional<unsigned> entry = getEntryAt(layout, mc.pos);
    pressed_ = entry && isChoosable(choices, *entry) ? entry : std::nullopt;
    return true;
}

bool Picker::msgLeftUp(const MouseCoords& mc)
{
    if(!isVisible())
        return false;
    const std::optional<unsigned> pressed = std::exchange(pressed_, std::nullopt);
    if(pressed && getEntryAt(getCurrentLayout(getChoices()), mc.pos) == pressed)
    {
        const Choose choose = choose_;
        close();
        choose(*pressed);
    }
    return true;
}

bool Picker::msgRightDown(const MouseCoords& /*mc*/)
{
    if(!isVisible())
        return false;
    close();
    return true;
}

bool Picker::msgMouseMove(const MouseCoords& mc)
{
    if(!isVisible())
        return false;
    const Choices choices = getChoices();
    hover_ = getEntryAt(getCurrentLayout(choices), mc.pos);
    return true;
}

bool Picker::msgKeyDown(const KeyEvent& ke)
{
    if(!isVisible() || ke.kt != KeyType::Escape)
        return false;
    close();
    return true;
}

void Picker::drawImpl()
{
    const Choices choices = getChoices();
    const Layout layout = getCurrentLayout(choices);
    const Window& desktop = *getParent();
    const DrawPoint origin = desktop.getDrawPos();
    const float scale = uiPainter::getScale();
    const float canvas = uiMenuTree::getVisible(desktop.getSize()).getHeight() / CANVAS_HEIGHT;

    uiPainter::fillRect(offsetBy(uiMenuTree::getVisible(desktop.getSize()), origin), DIM);
    const RectF frame = uiPainter::snap(offsetBy(layout.frame, origin), scale);
    uiPainter::dropShadow(frame, tok::RADIUS, tok::SHADOW_OFFSET, tok::SHADOW_BLUR, tok::SHADOW);
    uiPainter::fillRoundRect(frame, tok::RADIUS, tok::SURFACE);
    uiPainter::strokeRoundRect(frame, tok::RADIUS, tok::LINE_WIDTH, BRONZE_LIGHT);
    const float inner = PADDING * canvas / 5.f;
    uiPainter::strokeRoundRect(uiPainter::snap(frame.grown(-inner), scale), tok::RADIUS_SMALL, tok::LINE_WIDTH,
                               tok::withAlpha(BRONZE_LIGHT, INNER_LINE_ALPHA));

    // Title in the face of the titles with the name of the player beside it
    const float titleLeft = layout.frame.left + PADDING * canvas + static_cast<float>(origin.x);
    const float titleTop = layout.titleTop + static_cast<float>(origin.y);
    uiTheme::drawLabel(uiFont::Face::Title, layout.titleSize, toPoint(titleLeft, titleTop), choices.title,
                       FontStyle::LEFT | FontStyle::TOP, tok::toArgb(tok::TEXT));
    if(!choices.subject.empty() && NormalFont)
    {
        const float titleWidth = uiTheme::getLabelWidth(uiFont::Face::Title, layout.titleSize, choices.title)
                                   .value_or(static_cast<float>(NormalFont->getWidth(choices.title)));
        NormalFont->draw(toPoint(titleLeft + titleWidth + GAP * canvas, titleTop + layout.titleSize * 0.6f),
                         choices.subject, FontStyle::LEFT | FontStyle::VCENTER, tok::toArgb(tok::TEXT_QUIET));
    }
    const RectF closeRect = offsetBy(layout.close, origin);
    uiPainter::line(closeRect.left, closeRect.top, closeRect.right, closeRect.bottom, 2.f * tok::LINE_WIDTH,
                    BRONZE_LIGHT);
    uiPainter::line(closeRect.right, closeRect.top, closeRect.left, closeRect.bottom, 2.f * tok::LINE_WIDTH,
                    BRONZE_LIGHT);

    for(unsigned i = 0; i < layout.cells.size(); ++i)
        drawEntry(choices, layout, i);

    if(!choices.note.empty() && NormalFont)
    {
        NormalFont->draw(toPoint(titleLeft, layout.noteMiddle + static_cast<float>(origin.y)), choices.note,
                         FontStyle::LEFT | FontStyle::VCENTER, tok::toArgb(tok::TEXT_QUIET));
    }
}

void Picker::drawEntry(const Choices& choices, const Layout& layout, const unsigned index) const
{
    const Window& desktop = *getParent();
    const DrawPoint origin = desktop.getDrawPos();
    const uiPainter::RectF visible = uiMenuTree::getVisible(desktop.getSize());
    const float canvas = visible.getHeight() / CANVAS_HEIGHT;
    const float scale = uiPainter::getScale();
    const Entry& entry = choices.entries[index];
    const RectF cell = uiPainter::snap(offsetBy(layout.cells[index], origin), scale);
    const bool isCurrent = choices.current == index;
    const bool isHover = hover_ == index && isChoosable(choices, index);
    const glFont* font = NormalFont;
    const tok::Rgba edge = isCurrent ? BRONZE_LIGHT : (isHover ? BRONZE : CELL_EDGE);
    const float edgeWidth = (isCurrent ? 2.f : 1.f) * tok::LINE_WIDTH;

    switch(choices.kind)
    {
        case Kind::Pictures:
        {
            const float nameHeight =
              std::max(PICTURE_NAME_HEIGHT * canvas, NAME_LINES * (font ? font->getHeight() : 0));
            uiPainter::fillRoundRect(cell, tok::RADIUS, isHover ? tok::SURFACE_HOVER : tok::BAR);
            uiPainter::strokeRoundRect(cell, tok::RADIUS, edgeWidth, edge);
            const float inset = PICTURE_INSET * canvas;
            const RectF area(cell.left + inset, cell.top + inset, cell.right - inset, cell.bottom - nameHeight);
            if(entry.picture)
            {
                // The whole picture in the area, centred
                const Extent size = entry.picture->getSize();
                const float fit = std::min(area.getWidth() / std::max(1.f, static_cast<float>(size.x)),
                                           area.getHeight() / std::max(1.f, static_cast<float>(size.y)));
                const float w = static_cast<float>(size.x) * fit;
                const float h = static_cast<float>(size.y) * fit;
                const float x = (area.left + area.right - w) / 2.f;
                const float y = (area.top + area.bottom - h) / 2.f;
                // ITexture::Draw subtracts the origin of the picture, the whole picture fills the rectangle
                entry.picture->drawFull(
                  Rect(toPoint(x, y) + entry.picture->getOrigin(),
                       Extent(static_cast<unsigned>(std::round(w)), static_cast<unsigned>(std::round(h)))));
                if(!entry.owner.empty() && font)
                {
                    // Another player has this portrait too: his name on a dark band at the foot of the picture
                    const float bandTop = y + h - static_cast<float>(font->getHeight()) * 1.2f;
                    uiPainter::fillRect(RectF(x, bandTop, x + w, y + h), tok::withAlpha(tok::INK, 0.8f));
                    font->draw(toPoint((x + x + w) / 2.f, (bandTop + y + h) / 2.f), entry.owner,
                               FontStyle::CENTER | FontStyle::VCENTER, tok::toArgb(tok::TEXT),
                               static_cast<unsigned short>(w));
                }
            }
            if(font)
            {
                font->draw(toPoint((cell.left + cell.right) / 2.f, cell.bottom - nameHeight / 2.f), entry.text,
                           FontStyle::CENTER | FontStyle::VCENTER, tok::toArgb(tok::TEXT),
                           static_cast<unsigned short>(cell.getWidth()));
            }
            break;
        }
        case Kind::Swatches:
        {
            const RectF swatch(cell.left, cell.top, cell.right, cell.top + cell.getWidth());
            const float alpha = entry.isTaken ? TAKEN_ALPHA : 1.f;
            uiPainter::fillRoundRect(swatch, tok::RADIUS, tok::withAlpha(tok::fromArgb(entry.color), alpha));
            uiPainter::strokeRoundRect(swatch, tok::RADIUS, (isCurrent ? 3.f : 1.f) * tok::LINE_WIDTH, edge);
            if(entry.isTaken)
            {
                const float inset = swatch.getWidth() / 10.f;
                uiPainter::line(swatch.left + inset, swatch.bottom - inset, swatch.right - inset, swatch.top + inset,
                                std::max(2.f * tok::LINE_WIDTH, swatch.getWidth() / 20.f), tok::ACCENT);
            }
            if(isCurrent)
            {
                drawCheckMark((swatch.left + swatch.right) / 2.f, (swatch.top + swatch.bottom) / 2.f,
                              swatch.getWidth() / 2.f, tok::TEXT);
            }
            if(!entry.owner.empty() && font)
            {
                font->draw(toPoint((cell.left + cell.right) / 2.f, (swatch.bottom + cell.bottom) / 2.f), entry.owner,
                           FontStyle::CENTER | FontStyle::VCENTER, tok::toArgb(tok::TEXT_QUIET),
                           static_cast<unsigned short>(cell.getWidth() + GAP * canvas));
            }
            break;
        }
        case Kind::List:
        {
            if(isHover || isCurrent)
                uiPainter::fillRoundRect(cell, tok::RADIUS, isHover ? tok::SURFACE_HOVER : tok::BAR);
            uiPainter::strokeRoundRect(cell, tok::RADIUS, tok::LINE_WIDTH,
                                       tok::withAlpha(edge, isCurrent ? 1.f : 0.5f));
            if(isCurrent)
            {
                uiPainter::fillRect(RectF(cell.left, cell.top,
                                          cell.left + std::max(tok::LINE_WIDTH, LIST_BAR_WIDTH * canvas), cell.bottom),
                                    BRONZE_LIGHT);
            }
            const float middle = (cell.top + cell.bottom) / 2.f;
            float textLeft = cell.left + LIST_SYMBOL_LEFT * canvas;
            if(entry.symbol && uiMenuTree::hasSymbol(*entry.symbol, visible))
            {
                uiMenuTree::drawSymbol(*entry.symbol, visible, cell.left + LIST_SYMBOL_LEFT * canvas, middle, BRONZE);
                textLeft = cell.left + LIST_TEXT_LEFT * canvas;
            }
            if(font)
            {
                const bool isCentred = choices.entries.size() > LIST_MAX_ROWS;
                font->draw(toPoint(isCentred ? (cell.left + cell.right) / 2.f : textLeft, middle), entry.text,
                           (isCentred ? FontStyle::CENTER : FontStyle::LEFT) | FontStyle::VCENTER,
                           tok::toArgb(isCurrent ? BRONZE_LIGHT : tok::TEXT),
                           static_cast<unsigned short>(cell.right - textLeft));
            }
            break;
        }
    }
    if(isCurrent && choices.kind == Kind::Pictures)
    {
        // A badge with a check mark at the corner of the chosen portrait
        const float radius = BADGE_RADIUS * canvas;
        const RectF badge(cell.right - 2.f * radius, cell.top, cell.right, cell.top + 2.f * radius);
        uiPainter::fillRoundRect(badge, radius, BRONZE_LIGHT);
        drawCheckMark(badge.left + radius, badge.top + radius, radius, tok::INK);
    }
}

} // namespace graphicsMod::uiLookPicker
