// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewPanels.h"
#include "graphicsMod/farview/FarViewSwitcher.h"
#include <algorithm>
#include <optional>

namespace graphicsMod::farView::panels {

namespace {
    /// The lowest point of the switch of the views at the top, where the frame reaches under it
    std::optional<int> getSwitchBottom(const Extent& screenSize, const Rect& frame)
    {
        const switcher::Layout layout = switcher::getLayout(screenSize.x);
        if(frame.right <= layout.previous.left || frame.left >= layout.next.right)
            return std::nullopt;
        return std::max({layout.previous.bottom, layout.label.bottom, layout.next.bottom});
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

} // namespace graphicsMod::farView::panels
