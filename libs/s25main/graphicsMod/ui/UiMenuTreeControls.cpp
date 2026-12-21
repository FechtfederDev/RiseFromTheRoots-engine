// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiMenuTreeControls.h"
#include "UiFont.h"
#include "UiFooter.h"
#include "UiTheme.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/chronicle/ChronicleMenu.h"
#include "ogl/FontStyle.h"
#include "ogl/glFont.h"
#include "s25util/colors.h"
#include <algorithm>
#include <cmath>
#include <optional>

namespace graphicsMod::uiMenuTree {

namespace {
    namespace tok = uiTokens;
    /// Colours of the symbols in the design: bronze, on the accent button (quit) the colour of its text
    constexpr tok::Rgba SYMBOL_COLOR(0xc4, 0xa0, 0x6a, 0xff);
    constexpr tok::Rgba SYMBOL_ON_ACCENT_COLOR(0xfb, 0xf3, 0xe6, 0xff);
    /// Opacity of the symbol of a disabled button
    constexpr float DISABLED_ALPHA = 0.5f;
    /// Centre of the column of the symbols from the left edge of a button, in widths of a symbol: the symbols stand
    /// one above the other whatever the length of the texts, which start left beside them
    constexpr float SYMBOL_COLUMN = 1.5f;
    /// Fine outline of the buttons in the bronze of the engraving, which binds them to the picture of the tree
    constexpr tok::Rgba OUTLINE_COLOR(0xc4, 0xa0, 0x6a, 0xcc);
    /// Heading of a sub menu above the column as in the design: inscription capitals in bronze, the middle of the
    /// capitals at this part of a row above the top of the first button, then a hairline to the right edge of the
    /// column after a gap of this part of the size
    constexpr int FIRST_BUTTON_TOP = 180;
    /// The buttons of the menus of RttR are a row of this many units apart
    constexpr int ORIGINAL_ROW = 30;
    constexpr float HEADING_ROWS_ABOVE = 0.56f;
    constexpr float HEADING_SIZE_ROWS = 0.43f;
    constexpr float HEADING_LINE_GAP = 0.6f;
    constexpr tok::Rgba HEADING_COLOR(0xc4, 0xa0, 0x6a, 0xff);
    constexpr tok::Rgba HEADING_LINE_COLOR(0xc4, 0xa0, 0x6a, 0x66);

    /// The value on the line of the fine grid of the background next to it (up: the next line not before it)
    float toGrid(const float value, const bool up)
    {
        const float lines = value / tok::GRID_FINE_STEP;
        return (up ? std::ceil(lines) : std::round(lines)) * tok::GRID_FINE_STEP;
    }
} // namespace

uiPainter::RectF getVisible(const Extent& desktopSize)
{
    const Extent size = uiFooter::getVisibleSize(desktopSize);
    return uiPainter::RectF(0.f, 0.f, static_cast<float>(size.x), static_cast<float>(size.y));
}

uiPainter::RectF getColumnButtonRect(const uiPainter::RectF& visible, const int originalTop)
{
    // The edges of the column stand on lines of the grid of the background (the left one not nearer to the tree)
    const uiPainter::RectF rect = getButtonRect(visible, originalTop);
    const float left = toGrid(rect.left, true);
    const float right = std::max(toGrid(rect.right, false), left + tok::GRID_FINE_STEP);
    return uiPainter::RectF(left, rect.top, right, rect.bottom);
}

SymbolButton::SymbolButton(Window* parent, unsigned id, const DrawPoint& pos, const Extent& size, TextureColor tc,
                           const std::string& text, const glFont* font, Symbol symbol, int originalTop)
    : ctrlTextButton(parent, id, pos, size, tc, text, font, ""), symbol_(symbol), originalTop_(originalTop),
      originalPos_(pos), originalSize_(size)
{}

void SymbolButton::placeBesideTree(const uiPainter::RectF& visible)
{
    const uiPainter::RectF rect = getColumnButtonRect(visible, originalTop_);
    setPos(DrawPoint(static_cast<int>(rect.left), static_cast<int>(rect.top)));
    resize(Extent(static_cast<unsigned>(rect.getWidth()), static_cast<unsigned>(rect.getHeight())));
}

void SymbolButton::placeAsOriginal()
{
    setPos(originalPos_);
    resize(originalSize_);
}

void SymbolButton::drawContent() const
{
    if(!isShown())
    {
        ctrlTextButton::drawContent();
        return;
    }
    const float alpha = (isEnabled ? 1.f : DISABLED_ALPHA) * uiTheme::getEntranceAlpha();
    const float scale = uiPainter::getScale();
    uiPainter::strokeRoundRect(uiPainter::snap(uiPainter::toRectF(Rect(getDrawPos(), getSize())), scale), tok::RADIUS,
                               tok::LINE_WIDTH, tok::withAlpha(OUTLINE_COLOR, alpha));
    const bool isPressed = state == ButtonState::Pressed || isChecked;
    const int offset = isPressed ? static_cast<int>(contentOffset) : 0;
    const DrawPoint origin = getDrawPos() + DrawPoint(offset, offset);
    const int middle = origin.y + static_cast<int>(getSize().y / 2u);
    const bool isAccent = getTexture() == TextureColor::Red1 || getTexture() == TextureColor::Red2;
    const tok::Rgba color = tok::withAlpha(isAccent ? SYMBOL_ON_ACCENT_COLOR : SYMBOL_COLOR, alpha);
    drawSymbolAndText(getVisible(getParent()->getSize()), DrawPoint(origin.x, middle), symbol_, color, *font, text,
                      GetCurrentTextColor());
}

void drawSymbolAndText(const uiPainter::RectF& visible, const DrawPoint& leftMiddle, const Symbol symbol,
                       const tok::Rgba symbolColor, const glFont& font, const std::string& text,
                       const unsigned textColor)
{
    // The symbols in a column at the left, each text left-aligned beside its symbol
    const float symbolWidth = getSymbolWidth(visible);
    const float symbolCentre = static_cast<float>(leftMiddle.x) + (SYMBOL_COLUMN * symbolWidth);
    drawSymbol(symbol, visible, symbolCentre, static_cast<float>(leftMiddle.y), symbolColor);
    font.draw(DrawPoint(static_cast<int>(symbolCentre + (symbolWidth / 2.f) + getSymbolGap(visible)), leftMiddle.y),
              text, FontStyle::LEFT | FontStyle::VCENTER, textColor);
}

TreePicture::TreePicture(Window* parent, unsigned id, std::string heading)
    : Window(parent, id, DrawPoint(0, 0)), heading_(std::move(heading)), isContinued_(wasDrawnJustNow())
{}

SteadyText::SteadyText(Window* parent, unsigned id, const DrawPoint& pos, const std::string& text, unsigned color,
                       FontStyle format, const glFont* font)
    : ctrlText(parent, id, pos, text, color, format, font), isContinued_(wasDrawnJustNow())
{}

void SteadyText::drawImpl()
{
    std::optional<uiTheme::SteadyScope> steady;
    if(isContinued_)
        steady.emplace();
    ctrlText::drawImpl();
}

void TreePicture::drawImpl()
{
    const uiPainter::RectF visible = getVisible(getParent()->getSize());
    const float alpha = uiTheme::getEntranceAlpha();
    {
        std::optional<uiTheme::SteadyScope> steady;
        if(isContinued_)
            steady.emplace();
        if(!uiMenuTree::draw(visible, isContinued_ ? 1.f : alpha))
            return;
        chronicleMenu::draw(getChronicleRoom(visible), isContinued_ ? 1.f : alpha);
    }
    if(!heading_.empty())
        drawColumnHeading(visible, heading_, alpha);
}

void drawColumnHeading(const uiPainter::RectF& visible, const std::string& heading, const float alpha)
{
    const uiPainter::RectF first = getColumnButtonRect(visible, FIRST_BUTTON_TOP);
    const float row = getColumnButtonRect(visible, FIRST_BUTTON_TOP + ORIGINAL_ROW).top - first.top;
    float size = HEADING_SIZE_ROWS * row;
    // A heading wider than the column is made smaller until it fits
    if(const auto width = uiTheme::getLabelWidth(uiFont::Face::Title, size, heading);
       width && *width > first.getWidth())
        size *= first.getWidth() / *width;
    const float middle = first.top - (HEADING_ROWS_ABOVE * row);
    const DrawPoint pos(static_cast<int>(first.left), static_cast<int>(middle - (size / 2.f)));
    const tok::Rgba color = tok::withAlpha(HEADING_COLOR, alpha);
    uiTheme::drawLabel(uiFont::Face::Title, size, pos, heading, FontStyle::LEFT | FontStyle::TOP,
                       makeColor(color.a, color.r, color.g, color.b));
    if(const auto width = uiTheme::getLabelWidth(uiFont::Face::Title, size, heading))
    {
        const float scale = uiPainter::getScale();
        const float left = first.left + *width + (HEADING_LINE_GAP * size);
        if(left < first.right)
        {
            uiPainter::fillRect(
              uiPainter::snap(uiPainter::RectF(left, middle, first.right, middle + tok::LINE_WIDTH), scale),
              tok::withAlpha(HEADING_LINE_COLOR, alpha));
        }
    }
}

} // namespace graphicsMod::uiMenuTree
