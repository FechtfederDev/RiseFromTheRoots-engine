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

namespace graphicsMod::uiMenuTree {

namespace {
    namespace tok = uiTokens;
    /// Colours of the symbols in the design: bronze, on the accent button (quit) the colour of its text
    constexpr tok::Rgba SYMBOL_COLOR(0xc4, 0xa0, 0x6a, 0xff);
    constexpr tok::Rgba SYMBOL_ON_ACCENT_COLOR(0xfb, 0xf3, 0xe6, 0xff);
    /// Opacity of the symbol of a disabled button
    constexpr float DISABLED_ALPHA = 0.5f;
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
    const uiPainter::RectF rect = getButtonRect(visible, originalTop_);
    setPos(DrawPoint(static_cast<int>(rect.left), static_cast<int>(rect.top)));
    resize(Extent(static_cast<unsigned>(rect.getWidth()), static_cast<unsigned>(rect.getHeight())));
}

void SymbolButton::drawContent() const
{
    if(!isShown())
    {
        ctrlTextButton::drawContent();
        return;
    }
    // Symbol and text together in the middle of the button, the symbol left of the text
    const uiPainter::RectF visible = getVisible(getParent()->getSize());
    const float symbolWidth = getSymbolWidth(visible);
    const float gap = getSymbolGap(visible);
    const bool isPressed = state == ButtonState::Pressed || isChecked;
    const int offset = isPressed ? static_cast<int>(contentOffset) : 0;
    const DrawPoint center = getDrawPos() + getSize() / 2u + DrawPoint(offset, offset);
    const auto textWidth = static_cast<float>(font->getWidth(text));
    const float left = static_cast<float>(center.x) - ((symbolWidth + gap + textWidth) / 2.f);
    const bool isAccent = getTexture() == TextureColor::Red1 || getTexture() == TextureColor::Red2;
    const tok::Rgba color = tok::withAlpha(isAccent ? SYMBOL_ON_ACCENT_COLOR : SYMBOL_COLOR,
                                           (isEnabled ? 1.f : DISABLED_ALPHA) * uiTheme::getEntranceAlpha());
    drawSymbol(symbol_, visible, left + (symbolWidth / 2.f), static_cast<float>(center.y), color);
    font->draw(DrawPoint(static_cast<int>(left + symbolWidth + gap), center.y), text,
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
