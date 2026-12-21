// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewPanels.h"
#include "Loader.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/farview/FarViewGoodsPanel.h"
#include "graphicsMod/farview/FarViewSwitcher.h"
#include "graphicsMod/ui/UiTheme.h"
#include "ogl/glFont.h"
#include <algorithm>
#include <cmath>
#include <optional>

namespace graphicsMod::farView::panels {

namespace {
    /// The text of a tooltip as the texts of the windows, with free space round it
    constexpr float TOOLTIP_TEXT_SIZE = 13.f;
    constexpr int TOOLTIP_PAD = 6;
    /// The tooltip stands this far right of the tip of the mouse, as those of the game clear the cursor
    constexpr int TOOLTIP_MOUSE_GAP = 24;

    /// The lowest point of the switch of the views at the top, where the frame reaches under it
    std::optional<int> getSwitchBottom(const Extent& screenSize, const Rect& frame)
    {
        const switcher::Layout layout = switcher::getLayout(screenSize.x);
        if(frame.right <= layout.previous.left || frame.left >= layout.next.right)
            return std::nullopt;
        return std::max({layout.previous.bottom, layout.label.bottom, layout.next.bottom});
    }

    int getTextWidth(const std::string& text)
    {
        if(const auto width = uiTheme::getLabelWidth(uiFont::Face::Text, TOOLTIP_TEXT_SIZE, text))
            return static_cast<int>(std::ceil(*width));
        return static_cast<int>(SmallFont->getWidth(text));
    }
} // namespace

Rect getFrame(const Extent& screenSize, const Extent& size)
{
    const int top = std::max(SCREEN_MARGIN, (static_cast<int>(screenSize.y) - static_cast<int>(size.y)) / 2);
    return Rect(Position(SCREEN_MARGIN, top), size);
}

Rect getFrameBeside(const Extent& screenSize, const Rect& frame, const Extent& size)
{
    Rect beside(Position(frame.right + GAP, frame.top), size);
    if(const auto switchBottom = getSwitchBottom(screenSize, beside))
        beside.move(Position(0, std::max(0, *switchBottom + GAP - beside.top)));
    const int lowest = static_cast<int>(screenSize.y) - SCREEN_MARGIN;
    if(beside.bottom > lowest)
        beside.move(Position(0, std::max(SCREEN_MARGIN, lowest - static_cast<int>(size.y)) - beside.top));
    return beside;
}

void drawTooltip(const std::string& text)
{
    if(text.empty())
        return;
    const Position mouse = VIDEODRIVER.getMousePos();
    const Extent size(static_cast<unsigned>(getTextWidth(text) + 2 * TOOLTIP_PAD),
                      static_cast<unsigned>(TOOLTIP_TEXT_SIZE) + 2u * TOOLTIP_PAD);
    Position pos(mouse.x + TOOLTIP_MOUSE_GAP, mouse.y);
    // (at the left of the mouse where it would leave the screen)
    if(pos.x + static_cast<int>(size.x) > static_cast<int>(VIDEODRIVER.getRenderSize().x))
        pos.x = mouse.x - static_cast<int>(size.x);
    const Rect frame(pos, size);
    goodsPanel::drawFrame(frame);
    goodsPanel::drawText(uiFont::Face::Text, TOOLTIP_TEXT_SIZE,
                         DrawPoint(frame.left + TOOLTIP_PAD, goodsPanel::getCentreY(frame)), text,
                         FontStyle::LEFT | FontStyle::VCENTER, uiTokens::TEXT);
}

} // namespace graphicsMod::farView::panels
