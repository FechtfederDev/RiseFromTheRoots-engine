// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiMenuTreeControls.h"
#include "UiFooter.h"
#include "UiTheme.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/chronicle/ChronicleMenu.h"
#include "ogl/FontStyle.h"
#include "ogl/glFont.h"
#include <algorithm>
#include <cmath>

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

SymbolButton::SymbolButton(Window* parent, unsigned id, const DrawPoint& pos, const Extent& size, TextureColor tc,
                           const std::string& text, const glFont* font, Symbol symbol, int originalTop)
    : ctrlTextButton(parent, id, pos, size, tc, text, font, ""), symbol_(symbol), originalTop_(originalTop)
{}

void SymbolButton::placeBesideTree(const uiPainter::RectF& visible)
{
    // The edges of the column stand on lines of the grid of the background (the left one not nearer to the tree)
    const uiPainter::RectF rect = getButtonRect(visible, originalTop_);
    const float left = toGrid(rect.left, true);
    const float right = std::max(toGrid(rect.right, false), left + tok::GRID_FINE_STEP);
    setPos(DrawPoint(static_cast<int>(left), static_cast<int>(rect.top)));
    resize(Extent(static_cast<unsigned>(right - left), static_cast<unsigned>(rect.getHeight())));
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
    // The symbols in a column at the left, each text left-aligned beside its symbol
    const uiPainter::RectF visible = getVisible(getParent()->getSize());
    const float symbolWidth = getSymbolWidth(visible);
    const float gap = getSymbolGap(visible);
    const bool isPressed = state == ButtonState::Pressed || isChecked;
    const int offset = isPressed ? static_cast<int>(contentOffset) : 0;
    const DrawPoint origin = getDrawPos() + DrawPoint(offset, offset);
    const float symbolCentre = static_cast<float>(origin.x) + (SYMBOL_COLUMN * symbolWidth);
    const int middle = origin.y + static_cast<int>(getSize().y / 2u);
    const bool isAccent = getTexture() == TextureColor::Red1 || getTexture() == TextureColor::Red2;
    const tok::Rgba color = tok::withAlpha(isAccent ? SYMBOL_ON_ACCENT_COLOR : SYMBOL_COLOR, alpha);
    drawSymbol(symbol_, visible, symbolCentre, static_cast<float>(middle), color);
    font->draw(DrawPoint(static_cast<int>(symbolCentre + (symbolWidth / 2.f) + gap), middle), text,
               FontStyle::LEFT | FontStyle::VCENTER, GetCurrentTextColor());
}

TreePicture::TreePicture(Window* parent, unsigned id) : Window(parent, id, DrawPoint(0, 0)) {}

void TreePicture::drawImpl()
{
    const uiPainter::RectF visible = getVisible(getParent()->getSize());
    const float alpha = uiTheme::getEntranceAlpha();
    if(!uiMenuTree::draw(visible, alpha))
        return;
    chronicleMenu::draw(getChronicleRoom(visible), alpha);
}

} // namespace graphicsMod::uiMenuTree
